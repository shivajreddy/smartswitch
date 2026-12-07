/*
 * Host stand-ins for the few Zephyr APIs the SmartSwitch application sources use.
 * The simulator (sim.cpp) implements them on a virtual clock.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <cerrno>
#include <cstdint>

/* --- sys/util.h ---------------------------------------------------------------------------- */
#define BIT(n) (1UL << (n))
#define ARG_UNUSED(x) (void)(x)
/* IS_ENABLED(CONFIG_X) is 1 when CONFIG_X is defined as 1, else 0 (same trick as Zephyr). */
#define _XXXX1 _YYYY,
#define Z_IS_ENABLED3(ignore_this, val, ...) val
#define Z_IS_ENABLED2(one_or_two_args) Z_IS_ENABLED3(one_or_two_args 1, 0)
#define Z_IS_ENABLED1(config_macro) Z_IS_ENABLED2(_XXXX##config_macro)
#define IS_ENABLED(config_macro) Z_IS_ENABLED1(config_macro)

/* --- logging ------------------------------------------------------------------------------- */
void sim_log(char level, const char *fmt, ...);
#define LOG_MODULE_REGISTER(...)
#define LOG_MODULE_DECLARE(...)
#define LOG_ERR(...) sim_log('E', __VA_ARGS__)
#define LOG_WRN(...) sim_log('W', __VA_ARGS__)
#define LOG_INF(...) sim_log('I', __VA_ARGS__)
#define LOG_DBG(...) sim_log('D', __VA_ARGS__)

/* --- kernel -------------------------------------------------------------------------------- */
struct k_spinlock {
	int unused;
};
typedef int k_spinlock_key_t;
static inline k_spinlock_key_t k_spin_lock(struct k_spinlock *)
{
	return 0;
}
static inline void k_spin_unlock(struct k_spinlock *, k_spinlock_key_t) {}

/* Handlers run one at a time in the simulator, so there is nothing to lock: only count. */
void k_sched_lock(void);
void k_sched_unlock(void);

typedef long atomic_t;
typedef long atomic_val_t;
#define ATOMIC_INIT(i) (i)
static inline atomic_val_t atomic_get(const atomic_t *target)
{
	return *target;
}
static inline atomic_val_t atomic_set(atomic_t *target, atomic_val_t value)
{
	const atomic_val_t old = *target;
	*target = value;
	return old;
}
static inline atomic_val_t atomic_dec(atomic_t *target) /* returns the previous value, like Zephyr */
{
	return (*target)--;
}

struct k_work {
	int unused;
};
typedef void (*k_work_handler_t)(struct k_work *);
struct k_work_delayable {
	struct k_work work;
	k_work_handler_t handler;
	unsigned long long token; /* identifies the newest (re)schedule */
	bool pending;
};
struct k_timeout_t {
	long long ms;
};
#define K_MSEC(x) (k_timeout_t{ static_cast<long long>(x) })
#define K_SECONDS(x) K_MSEC(static_cast<long long>(x) * 1000)
#define K_MINUTES(x) K_SECONDS(static_cast<long long>(x) * 60)
#define K_NO_WAIT K_MSEC(0)

void k_work_init_delayable(struct k_work_delayable *dwork, k_work_handler_t handler);
int k_work_schedule(struct k_work_delayable *dwork, k_timeout_t delay);   /* no-op while pending */
int k_work_reschedule(struct k_work_delayable *dwork, k_timeout_t delay); /* replaces the deadline */
int k_work_cancel_delayable(struct k_work_delayable *dwork);

/* --- device, devicetree, GPIO, PWM ----------------------------------------------------------- */
struct device {
	const char *name;
};
#define DT_PATH(...) 0

typedef uint8_t gpio_pin_t;
typedef uint32_t gpio_flags_t;
struct gpio_dt_spec {
	const struct device *port;
	gpio_pin_t pin;
};
struct gpio_callback;
typedef void (*gpio_callback_handler_t)(const struct device *port, struct gpio_callback *cb, uint32_t pins);
struct gpio_callback {
	gpio_callback_handler_t handler;
	uint32_t pin_mask;
};
#define GPIO_INPUT 0x1U
#define GPIO_OUTPUT_INACTIVE 0x2U
#define GPIO_INT_EDGE_BOTH 0x4U

struct gpio_dt_spec sim_gpio_spec(const char *property);
#define GPIO_DT_SPEC_GET(node, property) sim_gpio_spec(#property)
bool gpio_is_ready_dt(const struct gpio_dt_spec *spec);
int gpio_pin_configure_dt(const struct gpio_dt_spec *spec, gpio_flags_t flags);
int gpio_pin_set_dt(const struct gpio_dt_spec *spec, int value);
int gpio_pin_get_dt(const struct gpio_dt_spec *spec);
void gpio_init_callback(struct gpio_callback *cb, gpio_callback_handler_t handler, uint32_t pin_mask);
int gpio_add_callback_dt(const struct gpio_dt_spec *spec, struct gpio_callback *cb);
int gpio_pin_interrupt_configure_dt(const struct gpio_dt_spec *spec, gpio_flags_t flags);

struct pwm_dt_spec {
	const struct device *dev;
};
struct pwm_dt_spec sim_pwm_spec(const char *name);
#define PWM_DT_SPEC_GET_BY_NAME(node, name) sim_pwm_spec(#name)
#define PWM_USEC(x) (static_cast<uint32_t>(x) * 1000U)
bool pwm_is_ready_dt(const struct pwm_dt_spec *spec);
int pwm_set_pulse_dt(const struct pwm_dt_spec *spec, uint32_t pulse_ns);
