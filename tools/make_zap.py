#!/usr/bin/env python3
"""Build firmware/src/default_zap/smartswitch.zap from Nordic's Matter add-on samples.

Data model (Matter 1.6, Thread, sleepy):
  EP0 Root Node  - root clusters from the light_bulb sample, minus OTA + Wi-Fi diagnostics,
                   plus ICD Management (Short Idle Time only), copied from light_switch.
  EP1 On/Off Light (0x0100) + Power Source (0x0011)
                 - Identify, Groups, On/Off, Descriptor from light_bulb (Level Control removed)
                 - Power Source (BAT feature) from smoke_co_alarm + BatVoltage/BatPercentRemaining.

Usage: python3 tools/make_zap.py <ncs-matter/samples dir> <output .zap>
Run `west zap-generate -z <output .zap>` afterwards to regenerate the C++ data model.
"""
import copy, json, sys
from pathlib import Path

samples = Path(sys.argv[1])
out = Path(sys.argv[2])
load = lambda p: json.load(open(samples / p))
lb = load('light_bulb/src/default_zap/light_bulb.zap')
ls = load('light_switch/src/default_zap/light_switch.zap')
sm = load('smoke_co_alarm/src/default_zap/smoke_co_alarm.zap')

def cluster(et, name, side='server'):
    for c in et['clusters']:
        if c['name'] == name and c['side'] == side:
            return c
    raise KeyError(name)

z = copy.deepcopy(lb)
ep0, ep1 = z['endpointTypes'][0], z['endpointTypes'][1]

# --- EP0: root node -----------------------------------------------------------------
drop = {('OTA Software Update Provider', 'client'), ('OTA Software Update Requestor', 'server'),
        ('Wi-Fi Network Diagnostics', 'server')}
ep0['clusters'] = [c for c in ep0['clusters'] if (c['name'], c['side']) not in drop]
keep_dt = [i for i, d in enumerate(ep0['deviceTypes']) if d['code'] != 18]  # drop OTA requestor
ep0['deviceTypes'] = [ep0['deviceTypes'][i] for i in keep_dt]
ep0['deviceVersions'] = [ep0['deviceVersions'][i] for i in keep_dt]
ep0['deviceIdentifiers'] = [ep0['deviceIdentifiers'][i] for i in keep_dt]
for i, d in enumerate(ep0['deviceTypes']):
    d['deviceTypeOrder'] = i
ep0['deviceTypeRef'] = copy.deepcopy(ep0['deviceTypes'][0])
ep0['deviceTypeName'], ep0['deviceTypeCode'] = ep0['deviceTypeRef']['name'], ep0['deviceTypeRef']['code']
ep0['clusters'].append(copy.deepcopy(cluster(ls['endpointTypes'][0], 'ICD Management')))
ep0['clusters'].sort(key=lambda c: (c['code'], c['side']))

# --- EP1: On/Off Light + battery Power Source ---------------------------------------
ep1['clusters'] = [c for c in ep1['clusters'] if c['name'] != 'Level Control']
ps = copy.deepcopy(cluster(sm['endpointTypes'][1], 'Power Source'))
tmpl = next(a for a in ps['attributes'] if a['code'] == 14)  # BatChargeLevel as a template
def attr(code, name, typ, default):
    a = copy.deepcopy(tmpl)
    a.update(code=code, name=name, type=typ, defaultValue=default, storageOption='RAM')
    return a
have = {a['code'] for a in ps['attributes']}
for a in (attr(11, 'BatVoltage', 'int32u', ''), attr(12, 'BatPercentRemaining', 'int8u', '')):
    if a['code'] not in have:
        ps['attributes'].append(a)
for a in ps['attributes']:
    if a['code'] == 2:           # Description
        a['defaultValue'] = 'Li-Po'
    if a['code'] == 16:          # BatReplaceability: 1 = NotReplaceable (built-in rechargeable)
        a['defaultValue'] = '1'
ps['attributes'].sort(key=lambda a: a['code'])
ep1['clusters'].append(ps)
ep1['clusters'].sort(key=lambda c: (c['code'], c['side']))

onoff = {'code': 256, 'profileId': 259, 'label': 'MA-onofflight', 'name': 'MA-onofflight', 'deviceTypeOrder': 0}
psrc = {'code': 17, 'profileId': 259, 'label': 'MA-powersource', 'name': 'MA-powersource', 'deviceTypeOrder': 1}
ep1['deviceTypes'] = [onoff, psrc]
ep1['deviceVersions'] = [3, 1]
ep1['deviceIdentifiers'] = [256, 17]
ep1['deviceTypeRef'] = copy.deepcopy(onoff)
ep1['deviceTypeName'], ep1['deviceTypeCode'] = 'MA-onofflight', 256
ep1['name'] = 'MA-onofflight'
z['endpoints'][1]['endpointTypeName'] = 'MA-onofflight'

# zcl/templates live in the Matter SDK: <workspace>/modules/lib/matter
for p in z['package']:
    p['path'] = p['path'].replace('../../../../../modules', '../../../../modules')

out.write_text(json.dumps(z, indent=2) + '\n')
print('wrote', out)
for et in z['endpointTypes']:
    print(et['name'], [d['name'] for d in et['deviceTypes']])
    print('   ', [(c['name'], c['side']) for c in et['clusters']])
