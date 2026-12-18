#include "Encoder.h"

#include <Arduino.h>

#include "driver/gpio.h"

namespace {
static const DRAM_ATTR int8_t quadrature_lut[16] = {
    0, -1, 1, 0,
    1, 0, 0, -1,
    -1, 0, 0, 1,
    0, 1, -1, 0,
};

static int               encoder_a_pin         = -1;
static int               encoder_b_pin         = -1;
static volatile int32_t  encoder_count         = 0;
static volatile uint8_t  encoder_state         = 0;
static volatile uint32_t encoder_last_event_us = 0;

static uint8_t IRAM_ATTR read_encoder_state_isr() {
    return (digitalRead(encoder_a_pin) << 1) | digitalRead(encoder_b_pin);
}

static void IRAM_ATTR encoder_isr() {
    uint8_t next_state = read_encoder_state_isr();
    int8_t  step       = quadrature_lut[(encoder_state << 2) | next_state];
    if (step) {
        encoder_count += step;
        encoder_last_event_us = micros();
    }
    encoder_state = next_state;
}
}

void init_encoder(int a_pin, int b_pin) {
    encoder_a_pin = a_pin;
    encoder_b_pin = b_pin;

    pinMode(encoder_a_pin, INPUT_PULLUP);
    pinMode(encoder_b_pin, INPUT_PULLUP);

    encoder_count = 0;
    encoder_state = read_encoder_state_isr();

    attachInterrupt(digitalPinToInterrupt(encoder_a_pin), encoder_isr, CHANGE);
    attachInterrupt(digitalPinToInterrupt(encoder_b_pin), encoder_isr, CHANGE);
}

int16_t get_encoder() {
    return (int16_t)encoder_count;
}

uint32_t encoder_event_us() {
    return encoder_last_event_us;
}
