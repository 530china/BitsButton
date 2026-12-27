#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

enum { MAX_EVENTS = 9 };
#define BITS_BTN_BUFFER_SIZE (MAX_EVENTS + 1)

#include "bits_button.c"

#define NUM_TEST_BUTTONS 16

static uint8_t s_levels[NUM_TEST_BUTTONS + 1];

static uint8_t read_test_level(struct button_obj_t *btn)
{
    return s_levels[btn->key_id];
}

static void run_ticks(size_t count)
{
    for (size_t i = 0; i < count; i++) {
        bits_button_ticks();
    }
}

static void simulate_click(uint16_t key_id)
{
    const size_t debounce_ticks = (BITS_BTN_DEBOUNCE_TIME_MS / BITS_BTN_TICKS_INTERVAL) + 2U;
    const size_t window_ticks = (BITS_BTN_TIME_WINDOW_TIME_MS / BITS_BTN_TICKS_INTERVAL) + 4U;

    s_levels[key_id] = 1U;
    run_ticks(debounce_ticks);
    s_levels[key_id] = 0U;
    run_ticks(debounce_ticks + window_ticks);
}

int main(void)
{
    static const bits_btn_obj_param_t param = {
        .long_press_start_time_ms = BITS_BTN_LONG_PRESS_START_TIME_MS,
        .long_press_period_trigger_ms = BITS_BTN_LONG_PRESS_PERIOD_TRIGGER_MS,
        .time_window_time_ms = BITS_BTN_TIME_WINDOW_TIME_MS,
    };

    button_obj_t buttons[NUM_TEST_BUTTONS];
    for (uint16_t i = 0; i < NUM_TEST_BUTTONS; i++) {
        buttons[i] = (button_obj_t)BITS_BUTTON_INIT((uint16_t)(i + 1U), 1, &param);
    }

    bits_btn_config_t config = {
        .btns = buttons,
        .btns_cnt = NUM_TEST_BUTTONS,
        .read_button_level_func = read_test_level,
        .bits_btn_result_cb = NULL,
        .bits_btn_debug_printf = NULL,
    };

    assert(bits_button_init(&config) == BITS_BTN_OK);
    assert(get_bits_btn_buffer_capacity() == 9U);
    assert(bits_btn_is_buffer_empty() == 1U);
    assert(bits_btn_is_buffer_full() == 0U);
    assert(get_bits_btn_buffer_used_count() == 0U);
    assert(get_bits_btn_buffer_overwrite_count() == 0U);

    // 1. Reproduce the 3-click check without reading between clicks.
    for (uint16_t id = 1U; id <= 3U; id++) {
        simulate_click(id);
    }
    assert(bits_btn_is_buffer_empty() == 0U);
    assert(bits_btn_is_buffer_full() == 0U);
    assert(get_bits_btn_buffer_used_count() == 3U);
    assert(get_bits_btn_buffer_overwrite_count() == 0U);

    // 2. Fill the remaining 6 slots to capacity (9).
    for (uint16_t id = 4U; id <= 9U; id++) {
        simulate_click(id);
    }
    assert(bits_btn_is_buffer_empty() == 0U);
    assert(bits_btn_is_buffer_full() == 1U);
    assert(get_bits_btn_buffer_used_count() == 9U);
    assert(get_bits_btn_buffer_overwrite_count() == 0U);

    // 3. Push 3 more clicks to force wraparound and overwrites.
    for (uint16_t id = 10U; id <= 12U; id++) {
        simulate_click(id);
    }
    assert(bits_btn_is_buffer_empty() == 0U);
    assert(bits_btn_is_buffer_full() == 1U);
    assert(get_bits_btn_buffer_used_count() == 9U);
    assert(get_bits_btn_buffer_overwrite_count() == 3U);

    // 4. Drain all 9 retained events and verify FIFO order (key IDs 4..12).
    bits_btn_result_t result;
    for (uint16_t expected_id = 4U; expected_id <= 12U; expected_id++) {
        assert(bits_button_get_key_result(&result) == 1U);
        assert(result.key_id == expected_id);
        assert(result.event == BTN_EVENT_FINISH);
        assert(bits_btn_is_buffer_full() == 0U);
        assert(get_bits_btn_buffer_used_count() == (size_t)(12U - expected_id));
    }
    assert(bits_btn_is_buffer_empty() == 1U);
    assert(bits_button_get_key_result(&result) == 0U);

    // 5. Wrap around again from non-zero read/write indices (write < read case).
    for (uint16_t id = 1U; id <= 5U; id++) {
        simulate_click(id);
    }
    assert(get_bits_btn_buffer_used_count() == 5U);
    assert(bits_btn_is_buffer_full() == 0U);
    assert(get_bits_btn_buffer_overwrite_count() == 3U);

    for (uint16_t expected_id = 1U; expected_id <= 2U; expected_id++) {
        assert(bits_button_get_key_result(&result) == 1U);
        assert(result.key_id == expected_id);
    }
    assert(get_bits_btn_buffer_used_count() == 3U);

    for (uint16_t id = 6U; id <= 13U; id++) {
        simulate_click(id);
    }
    assert(bits_btn_is_buffer_full() == 1U);
    assert(get_bits_btn_buffer_used_count() == 9U);
    assert(get_bits_btn_buffer_overwrite_count() == 5U);

    // Oldest two (3, 4) were overwritten; remaining FIFO order is 5..13.
    for (uint16_t expected_id = 5U; expected_id <= 13U; expected_id++) {
        assert(bits_button_get_key_result(&result) == 1U);
        assert(result.key_id == expected_id);
    }
    assert(bits_btn_is_buffer_empty() == 1U);
    assert(get_bits_btn_buffer_used_count() == 0U);

    printf("test_buffer_size_enum passed\n");
    return 0;
}
