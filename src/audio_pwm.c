/*
 * audio_pwm.c  -  Simple PWM audio output (Pitch Perfect, checkoff version)
 * See audio_pwm.h for how it works.
 */
#include "audio_pwm.h"

#include "pico/stdlib.h"
#include "hardware/pwm.h"
#include "hardware/irq.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"

static uint s_audio_slice;
static uint s_audio_chan;
static uint32_t s_rate;

/* FIFO: main loop writes at head, interrupt reads at tail. */
static int16_t s_fifo[AUDIO_FIFO_SIZE];
static volatile uint32_t s_head;
static volatile uint32_t s_tail;
static volatile uint32_t s_underruns;

/* ---------------- sample interrupt: runs once per audio sample ---------------- */
static void audio_sample_isr(void)
{
    if (!(pwm_get_irq_status_mask() & (1u << AUDIO_TIMER_SLICE))) return;  /* not ours */
    pwm_clear_irq(AUDIO_TIMER_SLICE);

    uint32_t tail = s_tail;
    if (tail != s_head) {
        int16_t s = s_fifo[tail & (AUDIO_FIFO_SIZE - 1)];
        s_tail = tail + 1;
        pwm_set_chan_level(s_audio_slice, s_audio_chan, audio_pwm_sample_to_level(s));
    } else {
        s_underruns++;   /* nothing queued: hold the last level */
    }
}

/* ---------------- setup ---------------- */
uint32_t audio_pwm_set_sample_rate(uint32_t rate)
{
    if (rate < 4000)  rate = 4000;
    if (rate > 48000) rate = 48000;
    audio_pwm_wait_done();

    /* Timer slice frequency = clk_sys / (wrap + 1). Use a bigger divider
     * only if wrap would not fit in 16 bits (very low rates). */
    uint32_t sys = clock_get_hz(clk_sys);
    uint32_t div = 1;
    uint32_t top = (sys + rate / 2) / rate;
    while (top > 65536u) { div++; top = (sys / div + rate / 2) / rate; }

    pwm_set_clkdiv_int_frac(AUDIO_TIMER_SLICE, (uint8_t)div, 0);
    pwm_set_wrap(AUDIO_TIMER_SLICE, (uint16_t)(top - 1));
    s_rate = sys / div / top;
    return s_rate;
}

uint32_t audio_pwm_get_sample_rate(void) { return s_rate; }

bool audio_pwm_init(uint32_t sample_rate_hz)
{
    /* Audio slice: clkdiv 1, wrap 1023 -> ~146 kHz carrier, far above hearing. */
    gpio_set_function(AUDIO_PWM_GPIO, GPIO_FUNC_PWM);
    s_audio_slice = pwm_gpio_to_slice_num(AUDIO_PWM_GPIO);
    s_audio_chan  = pwm_gpio_to_channel(AUDIO_PWM_GPIO);
    if (s_audio_slice == AUDIO_TIMER_SLICE) return false;   /* pick another pin/slice */

    pwm_config c = pwm_get_default_config();
    pwm_config_set_clkdiv_int(&c, 1);
    pwm_config_set_wrap(&c, AUDIO_PWM_WRAP);
    pwm_init(s_audio_slice, &c, true);

    /* Anti-pop: rise slowly from 0 V to the silence level (1.65 V) over ~200 ms. */
    for (uint32_t lvl = 0; lvl <= AUDIO_PWM_MIDPOINT; lvl++) {
        pwm_set_chan_level(s_audio_slice, s_audio_chan, (uint16_t)lvl);
        sleep_us(200000 / AUDIO_PWM_MIDPOINT);
    }

    /* Sample timer slice: no GPIO, just its wrap interrupt. */
    pwm_config t = pwm_get_default_config();
    pwm_init(AUDIO_TIMER_SLICE, &t, false);
    audio_pwm_set_sample_rate(sample_rate_hz);

    pwm_clear_irq(AUDIO_TIMER_SLICE);
    pwm_set_irq_enabled(AUDIO_TIMER_SLICE, true);
    irq_add_shared_handler(PWM_DEFAULT_IRQ_NUM(), audio_sample_isr,
                           PICO_SHARED_IRQ_HANDLER_DEFAULT_ORDER_PRIORITY);
    irq_set_enabled(PWM_DEFAULT_IRQ_NUM(), true);
    pwm_set_enabled(AUDIO_TIMER_SLICE, true);
    return true;
}

/* ---------------- feeding samples ---------------- */
void audio_pwm_write_sample(int16_t sample)
{
    while (s_head - s_tail >= AUDIO_FIFO_SIZE) tight_loop_contents();  /* FIFO full: wait */
    s_fifo[s_head & (AUDIO_FIFO_SIZE - 1)] = sample;
    __dmb();
    s_head = s_head + 1;
}

void audio_pwm_write(const int16_t *samples, size_t n)
{
    for (size_t i = 0; i < n; i++) audio_pwm_write_sample(samples[i]);
}

void audio_pwm_wait_done(void)
{
    while (s_head != s_tail) tight_loop_contents();
}

uint32_t audio_pwm_fifo_level(void) { return s_head - s_tail; }
uint32_t audio_pwm_underruns(void)  { return s_underruns; }
