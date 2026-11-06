#include <Arduino.h>
#include <SensorChannel.h>
#include <BaseSensor.h>

// ---------------------------------------------------------------------------
// Mock sensor used to drive SensorChannel in tests.
// ---------------------------------------------------------------------------
class MockSensor : public BaseSensor {
public:
    float value = 0.0f;
    bool ready = false;
    bool requested = false;

    void requestReading() override { requested = true; ready = false; }
    bool isReadingReady() const override { return ready; }
    void update() override { ready = true; }
};

// ---------------------------------------------------------------------------
// Tiny assertion helper (runs on device, reports via Serial).
// ---------------------------------------------------------------------------
static int tests_run = 0;
static int tests_passed = 0;

#define TEST_EQ(actual, expected, msg)                                           \
    do {                                                                         \
        tests_run++;                                                             \
        bool ok = (actual) == (expected);                                        \
        Serial.printf("%s %s (line %d)\n", ok ? "PASS" : "FAIL", msg, __LINE__); \
        if (ok) tests_passed++;                                                  \
    } while (0)

#define TEST_TRUE(cond, msg) TEST_EQ((cond) ? 1 : 0, 1, msg)
#define TEST_FALSE(cond, msg) TEST_EQ((cond) ? 1 : 0, 0, msg)

// ---------------------------------------------------------------------------
// SensorChannel<Float> – threshold change detection
// ---------------------------------------------------------------------------
void test_float_channel_reports_dirty_when_change_exceeds_threshold() {
    MockSensor s;
    s.value = 20.0f;
    SensorChannel<float> ch(&s, 20.0f, false, 0.5f);  // threshold 0.5

    ch.trigger();
    s.ready = true;
    s.value = 21.0f;          // delta 1.0 > 0.5 -> significant
    ch.update([](BaseSensor* x) { return ((MockSensor*)x)->value; });

    TEST_TRUE(ch.hasChanges(), "channel should be dirty when change > threshold");
    TEST_EQ(ch.getValue(), 21.0f, "channel value should update");
}

void test_float_channel_not_dirty_when_change_below_threshold() {
    MockSensor s;
    s.value = 20.0f;
    SensorChannel<float> ch(&s, 20.0f, false, 0.5f);  // threshold 0.5

    ch.trigger();
    s.ready = true;
    s.value = 20.2f;          // delta 0.2 < 0.5 -> not significant
    ch.update([](BaseSensor* x) { return ((MockSensor*)x)->value; });

    TEST_FALSE(ch.hasChanges(), "channel should NOT be dirty when change < threshold");
    TEST_EQ(ch.getValue(), 20.2f, "channel value still updates even if not dirty");
}

void test_float_channel_clear_changes_resets_dirty() {
    MockSensor s;
    s.value = 20.0f;
    SensorChannel<float> ch(&s, 20.0f, false, 0.5f);

    ch.trigger();
    s.ready = true;
    s.value = 21.0f;
    ch.update([](BaseSensor* x) { return ((MockSensor*)x)->value; });
    TEST_TRUE(ch.hasChanges(), "dirty before clear");

    ch.clearChanges();
    TEST_FALSE(ch.hasChanges(), "not dirty after clearChanges");
}

// ---------------------------------------------------------------------------
// SensorChannel<bool> – direct change detection
// ---------------------------------------------------------------------------
void test_bool_channel_detects_change() {
    MockSensor s;
    SensorChannel<bool> ch(&s, false, false, false);  // threshold unused for bool

    // boolean channel: first trigger reads synchronously-ish path; simulate ready
    ch.trigger();
    s.ready = true;
    s.value = 1.0f;   // true
    ch.update([](BaseSensor* x) { return ((MockSensor*)x)->value > 0.5f; });

    TEST_TRUE(ch.hasChanges(), "bool channel dirty on change");
    TEST_EQ(ch.getValue(), true, "bool channel value true");
}

void test_bool_channel_no_change_not_dirty() {
    MockSensor s;
    SensorChannel<bool> ch(&s, true, false, false);

    ch.trigger();
    s.ready = true;
    s.value = 1.0f;   // still true -> no change
    ch.update([](BaseSensor* x) { return ((MockSensor*)x)->value > 0.5f; });

    TEST_FALSE(ch.hasChanges(), "bool channel not dirty when value unchanged");
}

// ---------------------------------------------------------------------------
// Entry point (runs on device)
// ---------------------------------------------------------------------------
void setup() {
    Serial.begin(115200);
    delay(500);
    Serial.println("\n--- RoomMonitor Unit Tests: SensorChannel ---");

    test_float_channel_reports_dirty_when_change_exceeds_threshold();
    test_float_channel_not_dirty_when_change_below_threshold();
    test_float_channel_clear_changes_resets_dirty();
    test_bool_channel_detects_change();
    test_bool_channel_no_change_not_dirty();

    Serial.printf("\n--- Results: %d/%d tests passed ---\n",
                  tests_passed, tests_run);
}

void loop() {}
