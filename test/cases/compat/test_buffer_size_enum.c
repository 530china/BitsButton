/* test_buffer_size_enum.c - Enum-based BITS_BTN_BUFFER_SIZE regression tests */
#include "unity.h"
#include "bits_button.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define NUM_TEST_BUTTONS 16U
/* buffer_size_enum_config.h sets BITS_BTN_BUFFER_SIZE to (MAX_EVENTS + 1) = 10
 * for this target's bits_button.c compilation unit, so usable capacity is 9
 * regardless of any global -DBITS_BTN_BUFFER_SIZE=... build flag. */
#define EXPECTED_ENUM_CAPACITY 9U

static const bits_btn_obj_param_t s_param = {
    .long_press_start_time_ms = BITS_BTN_LONG_PRESS_START_TIME_MS,
    .long_press_period_trigger_ms = BITS_BTN_LONG_PRESS_PERIOD_TRIGGER_MS,
    .time_window_time_ms = BITS_BTN_TIME_WINDOW_TIME_MS,
};

static button_obj_t s_buttons[NUM_TEST_BUTTONS];
static uint8_t s_levels[NUM_TEST_BUTTONS + 1U];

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

void setUp(void)
{
    memset(s_levels, 0, sizeof(s_levels));
    for (uint16_t i = 0; i < NUM_TEST_BUTTONS; i++) {
        s_buttons[i] = (button_obj_t)BITS_BUTTON_INIT((uint16_t)(i + 1U), 1, &s_param);
    }

    bits_btn_config_t config = {
        .btns = s_buttons,
        .btns_cnt = NUM_TEST_BUTTONS,
        .btns_combo = NULL,
        .btns_combo_cnt = 0,
        .read_button_level_func = read_test_level,
        .bits_btn_result_cb = NULL,
        .bits_btn_debug_printf = NULL,
    };

    TEST_ASSERT_EQUAL_INT32(BITS_BTN_OK, bits_button_init(&config));
}

void tearDown(void)
{
}

static void test_enum_buffer_size_three_clicks_no_false_full(void)
{
    TEST_ASSERT_EQUAL_size_t(EXPECTED_ENUM_CAPACITY, get_bits_btn_buffer_capacity());
    TEST_ASSERT_TRUE(bits_btn_is_buffer_empty());
    TEST_ASSERT_FALSE(bits_btn_is_buffer_full());
    TEST_ASSERT_EQUAL_size_t(0U, get_bits_btn_buffer_used_count());
    TEST_ASSERT_EQUAL_size_t(0U, get_bits_btn_buffer_overwrite_count());

    /* First click must not fill a 9-event ring buffer (catches preprocessor MAX_EVENTS==0 bug). */
    simulate_click(1U);
    TEST_ASSERT_FALSE(bits_btn_is_buffer_empty());
    TEST_ASSERT_FALSE(bits_btn_is_buffer_full());
    TEST_ASSERT_EQUAL_size_t(1U, get_bits_btn_buffer_used_count());
    TEST_ASSERT_EQUAL_size_t(0U, get_bits_btn_buffer_overwrite_count());

    /* Two more clicks without reading between them. */
    simulate_click(2U);
    simulate_click(3U);
    TEST_ASSERT_FALSE(bits_btn_is_buffer_empty());
    TEST_ASSERT_FALSE(bits_btn_is_buffer_full());
    TEST_ASSERT_EQUAL_size_t(3U, get_bits_btn_buffer_used_count());
    TEST_ASSERT_EQUAL_size_t(0U, get_bits_btn_buffer_overwrite_count());

    /* Read back all three clicks in FIFO order. */
    bits_btn_result_t result;
    for (uint16_t expected_id = 1U; expected_id <= 3U; expected_id++) {
        TEST_ASSERT_TRUE(bits_button_get_key_result(&result));
        TEST_ASSERT_EQUAL_UINT16(expected_id, result.key_id);
        TEST_ASSERT_EQUAL_UINT8(BTN_EVENT_FINISH, result.event);
    }
    TEST_ASSERT_TRUE(bits_btn_is_buffer_empty());
    TEST_ASSERT_EQUAL_size_t(0U, get_bits_btn_buffer_used_count());
    TEST_ASSERT_FALSE(bits_button_get_key_result(&result));
}

static void test_enum_buffer_size_fill_overwrite_and_fifo_drain(void)
{
    TEST_ASSERT_EQUAL_size_t(EXPECTED_ENUM_CAPACITY, get_bits_btn_buffer_capacity());

    /* Fill all 9 slots without triggering overwrites. */
    for (uint16_t id = 1U; id <= 9U; id++) {
        simulate_click(id);
    }
    TEST_ASSERT_FALSE(bits_btn_is_buffer_empty());
    TEST_ASSERT_TRUE(bits_btn_is_buffer_full());
    TEST_ASSERT_EQUAL_size_t(9U, get_bits_btn_buffer_used_count());
    TEST_ASSERT_EQUAL_size_t(0U, get_bits_btn_buffer_overwrite_count());

    /* Push 3 more clicks to force wraparound and overwrite key IDs 1..3. */
    for (uint16_t id = 10U; id <= 12U; id++) {
        simulate_click(id);
    }
    TEST_ASSERT_FALSE(bits_btn_is_buffer_empty());
    TEST_ASSERT_TRUE(bits_btn_is_buffer_full());
    TEST_ASSERT_EQUAL_size_t(9U, get_bits_btn_buffer_used_count());
    TEST_ASSERT_EQUAL_size_t(3U, get_bits_btn_buffer_overwrite_count());

    /* Drain all 9 retained events and verify FIFO order (key IDs 4..12). */
    bits_btn_result_t result;
    for (uint16_t expected_id = 4U; expected_id <= 12U; expected_id++) {
        TEST_ASSERT_TRUE(bits_button_get_key_result(&result));
        TEST_ASSERT_EQUAL_UINT16(expected_id, result.key_id);
        TEST_ASSERT_EQUAL_UINT8(BTN_EVENT_FINISH, result.event);
        TEST_ASSERT_FALSE(bits_btn_is_buffer_full());
        TEST_ASSERT_EQUAL_size_t((size_t)(12U - expected_id), get_bits_btn_buffer_used_count());
    }
    TEST_ASSERT_TRUE(bits_btn_is_buffer_empty());
    TEST_ASSERT_FALSE(bits_button_get_key_result(&result));
}

static void test_enum_buffer_size_wraparound_write_before_read(void)
{
    bits_btn_result_t result;

    /* Advance write_idx to 6 and read_idx to 4 (2 events queued: key IDs 5, 6). */
    for (uint16_t id = 1U; id <= 6U; id++) {
        simulate_click(id);
    }
    for (uint16_t expected_id = 1U; expected_id <= 4U; expected_id++) {
        TEST_ASSERT_TRUE(bits_button_get_key_result(&result));
        TEST_ASSERT_EQUAL_UINT16(expected_id, result.key_id);
    }
    TEST_ASSERT_EQUAL_size_t(2U, get_bits_btn_buffer_used_count());
    TEST_ASSERT_EQUAL_size_t(0U, get_bits_btn_buffer_overwrite_count());

    /* Push 5 more clicks so write_idx wraps past 10 to 1 while read_idx stays 4 (write < read, not full). */
    for (uint16_t id = 7U; id <= 11U; id++) {
        simulate_click(id);
    }
    TEST_ASSERT_FALSE(bits_btn_is_buffer_empty());
    TEST_ASSERT_FALSE(bits_btn_is_buffer_full());
    TEST_ASSERT_EQUAL_size_t(7U, get_bits_btn_buffer_used_count());
    TEST_ASSERT_EQUAL_size_t(0U, get_bits_btn_buffer_overwrite_count());

    /* Push 4 more clicks: 2 fill the remaining slots, 2 overwrite key IDs 5 and 6. */
    for (uint16_t id = 12U; id <= 15U; id++) {
        simulate_click(id);
    }
    TEST_ASSERT_TRUE(bits_btn_is_buffer_full());
    TEST_ASSERT_EQUAL_size_t(9U, get_bits_btn_buffer_used_count());
    TEST_ASSERT_EQUAL_size_t(2U, get_bits_btn_buffer_overwrite_count());

    /* Remaining FIFO order across the wraparound boundary is key IDs 7..15. */
    for (uint16_t expected_id = 7U; expected_id <= 15U; expected_id++) {
        TEST_ASSERT_TRUE(bits_button_get_key_result(&result));
        TEST_ASSERT_EQUAL_UINT16(expected_id, result.key_id);
        TEST_ASSERT_EQUAL_UINT8(BTN_EVENT_FINISH, result.event);
        TEST_ASSERT_EQUAL_size_t((size_t)(15U - expected_id), get_bits_btn_buffer_used_count());
    }
    TEST_ASSERT_TRUE(bits_btn_is_buffer_empty());
    TEST_ASSERT_EQUAL_size_t(0U, get_bits_btn_buffer_used_count());
    TEST_ASSERT_FALSE(bits_button_get_key_result(&result));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_enum_buffer_size_three_clicks_no_false_full);
    RUN_TEST(test_enum_buffer_size_fill_overwrite_and_fifo_drain);
    RUN_TEST(test_enum_buffer_size_wraparound_write_before_read);
    return UNITY_END();
}
