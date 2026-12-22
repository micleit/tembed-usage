#pragma once

#include <Arduino.h>
#include <SPI.h>
#include "canvas.h"

class Display : public Canvas {
public:
    enum class Backlight { Off, Dim, Full };

    void begin() {
        pixels = static_cast<uint16_t*>(ps_malloc(width * height * sizeof(uint16_t)));
        if (!pixels) pixels = new uint16_t[width * height];
        pinMode(15, OUTPUT);
        digitalWrite(15, HIGH);
        for (int pin : {12, 13, 41}) {
            pinMode(pin, OUTPUT);
            digitalWrite(pin, HIGH);
        }
        pinMode(16, OUTPUT);
        pinMode(backlightPin, OUTPUT);
        digitalWrite(backlightPin, LOW);
        backlight = Backlight::Off;
        delay(20);
        bus.begin(11, 10, 9, -1);
        beginTransfer();
        command(0x01);
        delay(150);
        command(0x11);
        delay(120);
        // ST7789V panel timings, power and gamma from LilyGO's TFT_eSPI setup.
        command(0x13);
        command(0x36, {0x08});
        command(0xb6, {0x0a, 0x82});
        command(0xb0, {0x00, 0xe0});
        command(0x3a, {0x55});
        delay(10);
        command(0xb2, {0x0c, 0x0c, 0x00, 0x33, 0x33});
        command(0xb7, {0x35});
        command(0xbb, {0x28});
        command(0xc0, {0x0c});
        command(0xc2, {0x01, 0xff});
        command(0xc3, {0x10});
        command(0xc4, {0x20});
        command(0xc6, {0x0f});
        command(0xd0, {0xa4, 0xa1});
        command(0xe0, {0xd0, 0x00, 0x02, 0x07, 0x0a, 0x28, 0x32,
                       0x44, 0x42, 0x06, 0x0e, 0x12, 0x14, 0x17});
        command(0xe1, {0xd0, 0x00, 0x02, 0x07, 0x0a, 0x28, 0x31,
                       0x54, 0x47, 0x0e, 0x1c, 0x17, 0x1b, 0x1e});
        command(0x21);
        command(0x2a, {0, 0, 0, 239});
        command(0x2b, {0, 0, 1, 63});
        delay(120);
        command(0x29);
        delay(120);
        command(0x36, {0xa8});
        endTransfer();
    }

    void present() {
        beginTransfer();
        command(0x2a, {0, 0, 1, 63});
        command(0x2b, {0, 35, 0, 204});
        digitalWrite(41, LOW);
        digitalWrite(16, LOW);
        bus.write(0x2c);
        digitalWrite(16, HIGH);
        bus.writeBytes(reinterpret_cast<uint8_t*>(pixels), width * height * sizeof(uint16_t));
        digitalWrite(41, HIGH);
        endTransfer();
    }

    void setBacklight(Backlight level) {
        if (level == backlight) return;
        backlight = level;
        digitalWrite(backlightPin, LOW);
        if (level == Backlight::Off) return;

        // Reset the AW9364 pulse counter. The first rising edge enables full current.
        delay(4);
        digitalWrite(backlightPin, HIGH);
        if (level == Backlight::Dim) {
            delayMicroseconds(25);
            portENTER_CRITICAL(&backlightMux);
            for (int pulse = 0; pulse < 12; ++pulse) {
                digitalWrite(backlightPin, LOW);
                delayMicroseconds(3);
                digitalWrite(backlightPin, HIGH);
                delayMicroseconds(3);
            }
            portEXIT_CRITICAL(&backlightMux);
        }
    }

    void sleep() {
        setBacklight(Backlight::Off);
        beginTransfer();
        command(0x28); // Display off.
        command(0x10); // Sleep in.
        endTransfer();
        delay(120);
    }

private:
    static constexpr int backlightPin = 21;
    Backlight backlight = Backlight::Off;
    portMUX_TYPE backlightMux = portMUX_INITIALIZER_UNLOCKED;
    SPIClass bus{FSPI};
    void beginTransfer() {
        // The verified LilyGO recovery image uses the ESP32-S3 SPI2 host and mode 3.
        bus.beginTransaction(SPISettings(80000000, MSBFIRST, SPI_MODE3));
    }

    void endTransfer() {
        bus.endTransaction();
    }

    void command(uint8_t value, std::initializer_list<uint8_t> arguments = {}) {
        digitalWrite(16, LOW);
        digitalWrite(41, LOW);
        bus.write(value);
        digitalWrite(41, HIGH);
        digitalWrite(16, HIGH);
        if (arguments.size()) {
            digitalWrite(41, LOW);
            for (uint8_t argument : arguments) bus.write(argument);
            digitalWrite(41, HIGH);
        }
    }
};
