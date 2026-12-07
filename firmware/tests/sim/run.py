#!/usr/bin/env python3
"""Run the SmartSwitch application logic on a simulated device (see sim.cpp).

    python3 firmware/tests/sim/run.py                   # the four configurations below
    python3 firmware/tests/sim/run.py --seeds 1000      # more random runs per configuration

Needs a C++20 compiler: $CXX, or c++ / g++ / clang++ on the PATH, or Visual Studio's cl.
"""
import argparse
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
SOURCES = ['app_task.cpp', 'actuator.cpp', 'state_sensor.cpp', 'zcl_callbacks.cpp']
CONFIGURATIONS = {  # name: Kconfig options that differ from the defaults
    'normal, sensor': {},
    'normal, no sensor': {'SMARTSWITCH_STATE_SENSOR': 'n'},
    '3-way, sensor': {'SMARTSWITCH_THREE_WAY': 'y'},
    '3-way, no sensor': {'SMARTSWITCH_THREE_WAY': 'y', 'SMARTSWITCH_STATE_SENSOR': 'n'},
}
# Headers the application includes, and the stand-in that answers for each.
SHIMS = {
    'zephyr_fake.h': ['zephyr/kernel.h', 'zephyr/device.h', 'zephyr/drivers/gpio.h', 'zephyr/drivers/pwm.h',
                      'zephyr/logging/log.h'],
    'matter_fake.h': ['platform/CHIPDeviceLayer.h', 'app/matter_init.h', 'app/task_executor.h', 'board/board.h',
                      'clusters/identify.h', 'app-common/zap-generated/attributes/Accessors.h',
                      'app-common/zap-generated/ids/Attributes.h', 'app-common/zap-generated/ids/Clusters.h',
                      'app/ConcreteAttributePath.h', 'app/clusters/power-source-server/power-source-server.h',
                      'app/persistence/AttributePersistenceProviderInstance.h',
                      'app/persistence/DefaultAttributePersistenceProvider.h', 'app/server/Server.h'],
}
# (name, script, where the rocker must end up, needs the sensor). Every case starts with the rocker and the
# Home tile OFF. Times are ms after power-up; PlayEvent() in sim.cpp lists the events.
DIRECTED = [
    ('one command each way', '5000:1,15000:0,25000:t,35000:t', 0, False),
    ('two commands in quick succession', '5000:t,5200:t', 0, False),
    ('three commands in quick succession', '5000:t,5200:t,5450:t', 1, False),
    ('command while the previous push returns', '5000:t,5600:t', 0, False),
    ('shell push, then a hub command', '5000:s1,5300:t,15000:s0', 0, False),
    ('commands on a battery that sags after the first', '8000:b,8001:t,15000:t,23000:t', 1, False),
    ('press by hand, both ways', '5000:p,15000:p', 0, True),
    ('press by hand just after a push: the press stands', '5000:t,5930:p', 0, True),
    ('press by hand while a push returns: taken for a failed push', '5000:t,5700:p', 1, True),
    ('press by hand, then a command before the press is debounced', '5000:p,5040:t', 1, True),
    ('two presses around the end of a push, then a command', '5000:t,5700:p,5990:p,6030:t', 0, True),
    ('push that fails once: the retry does it', '5000:f,5001:t', 1, True),
    ('push that fails twice: the tile goes back', '5000:f,5001:f,5002:t', 0, True),
    ('rocker twitches just as a failed push is checked', '5000:f,5001:t,6035:p,6050:p', 1, True),
]


def kconfig(path, overrides):
    """Values of the SMARTSWITCH_* options: the defaults in Kconfig, then `overrides`."""
    options, current = {}, None
    for line in path.read_text(encoding='utf-8').splitlines():
        match = re.match(r'config (SMARTSWITCH_\w+)', line)
        if match:
            current = options.setdefault(match.group(1), {'default': 'n', 'depends': None})
        elif line and not line[0].isspace():
            current = None
        elif current is not None:
            text = line.strip()
            if match := re.match(r'default (\S+)$', text):
                current['default'] = match.group(1)
            elif match := re.match(r'depends on (SMARTSWITCH_\w+)$', text):
                current['depends'] = match.group(1)
            elif text.startswith(('default', 'depends on', 'select', 'imply')):
                sys.exit(f'{path}: this script does not understand "{text}"')
    unknown = set(overrides) - set(options)
    if unknown:
        sys.exit(f'not in {path}: {", ".join(sorted(unknown))}')
    values = {name: overrides.get(name, option['default']) for name, option in options.items()}
    return {name: value for name, value in values.items()
            if value != 'n' and values.get(options[name]['depends'], 'y') != 'n'}


def compiler():
    """Returns (command, is it MSVC, environment to run it in)."""
    names = [os.environ['CXX']] if os.environ.get('CXX') else ['c++', 'g++', 'clang++']
    for name in names:
        if shutil.which(name):
            return name, Path(name).stem.lower() == 'cl', None
    vswhere = Path(os.environ.get('ProgramFiles(x86)', '')) / 'Microsoft Visual Studio/Installer/vswhere.exe'
    if names[0] in ('cl', 'c++') and vswhere.exists():
        found = subprocess.run([str(vswhere), '-latest', '-products', '*', '-property', 'installationPath'],
                               capture_output=True, text=True).stdout.strip()
        vcvars = Path(found) / 'VC/Auxiliary/Build/vcvars64.bat'
        if found and vcvars.exists():
            dump = subprocess.run(f'"{vcvars}" >nul 2>&1 && set', shell=True, capture_output=True, text=True).stdout
            env = dict(line.split('=', 1) for line in dump.splitlines() if '=' in line)
            cl = shutil.which('cl', path=env.get('PATH', env.get('Path')))
            if cl:
                return cl, True, env
    sys.exit('no C++ compiler found: set CXX, or install g++, clang++ or Visual Studio')


def build(name, overrides, firmware, work, tool):
    command, msvc, env = tool
    out = work / re.sub(r'\W+', '_', name)
    include = out / 'include'
    for stand_in, headers in SHIMS.items():
        for header in headers:
            (include / header).parent.mkdir(parents=True, exist_ok=True)
            (include / header).write_text(f'#include "{stand_in}"\n')
    config = ['#define CONFIG_CHIP_APP_LOG_LEVEL 3']
    config += [f'#define CONFIG_{option} {1 if value == "y" else value}'
               for option, value in kconfig(firmware / 'Kconfig', overrides).items()]
    (out / 'autoconf.h').write_text('\n'.join(config) + '\n')
    sources = [str(HERE / 'sim.cpp')] + [str(firmware / 'src' / source) for source in SOURCES]
    dirs = [str(include), str(HERE / 'fake'), str(firmware / 'src')]
    exe = out / ('sim.exe' if os.name == 'nt' else 'sim')
    if msvc:
        args = [command, '/nologo', '/std:c++20', '/Zc:preprocessor', '/EHsc', '/O1', '/W3', f'/FI{out / "autoconf.h"}',
                *[f'/I{d}' for d in dirs], f'/Fe{exe}', f'/Fo{out}{os.sep}', *sources]
    else:
        args = [command, '-std=gnu++20', '-O1', '-Wall', '-include', str(out / 'autoconf.h'),
                *[f'-I{d}' for d in dirs], '-o', str(exe), *sources]
    result = subprocess.run(args, capture_output=True, text=True, env=env)
    if result.returncode != 0:
        output = (result.stdout + result.stderr).splitlines()
        return None, '\n'.join([line for line in output if 'error' in line.lower()][:8] or output[-8:])
    return exe, ''


def run(exe, arguments):
    result = subprocess.run([str(exe), *arguments], capture_output=True, text=True)
    return result.returncode == 0, result.stdout.strip()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--firmware', type=Path, default=HERE.parents[1], help='firmware directory (Kconfig and src/)')
    ap.add_argument('--seeds', type=int, default=200, help='random runs per configuration')
    ap.add_argument('--events', type=int, default=300, help='events per random run')
    ap.add_argument('--keep', type=Path, help='build here and keep the binaries, e.g. to replay a failure')
    a = ap.parse_args()

    tool = compiler()
    work = (a.keep or Path(tempfile.mkdtemp(prefix='ssim_'))).resolve()
    failed = False
    try:
        for name, overrides in CONFIGURATIONS.items():
            exe, errors = build(name, overrides, a.firmware.resolve(), work, tool)
            if exe is None:
                failed = True
                print(f'{name}: DOES NOT COMPILE\n' + '\n'.join('    ' + line for line in errors.splitlines()))
                continue
            sensor = 'no sensor' not in name
            cases = [case for case in DIRECTED if sensor or not case[3]]
            problems = []
            for title, script, expect, _ in cases:
                ok, output = run(exe, ['--script', script, '--rocker', '0', '--tile', '0', '--expect', str(expect)])
                if not ok:
                    problems.append(f'{title}:\n{output}')
            with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool:
                jobs = {seed: pool.submit(run, exe, [str(seed), str(a.events)]) for seed in range(1, a.seeds + 1)}
            bad = {seed: job.result()[1] for seed, job in jobs.items() if not job.result()[0]}
            problems += [f'random run, seed {seed}:\n{bad[seed]}' for seed in sorted(bad)[:2]]
            if problems:
                failed = True
                print(f'{name}: FAILED ({len(problems) - min(len(bad), 2)} of {len(cases)} directed cases, '
                      f'{len(bad)} of {a.seeds} random runs)')
                for problem in problems:
                    print('\n'.join('    ' + line for line in problem.splitlines()))
            else:
                print(f'{name}: ok ({len(cases)} directed cases, {a.seeds} random runs of {a.events} events)')
    finally:
        if not a.keep:
            shutil.rmtree(work, ignore_errors=True)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
