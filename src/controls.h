struct Button {
    explicit Button(int gpio) : pin(gpio) {}

    int pin;
    bool raw = false;
    bool stable = false;
    uint32_t changed = 0;

    bool pressed() {
        const bool down = digitalRead(pin) == LOW;
        if (down != raw) {
            raw = down;
            changed = millis();
        }
        if (raw == stable || millis() - changed < 25) return false;
        stable = raw;
        return stable;
    }
};

Button selectButton{0};
constexpr gpio_num_t wakeButtonPin = GPIO_NUM_6;
Button backButton{wakeButtonPin};

int dialPosition = 0;
int quarterSteps = 0;
std::atomic<int> dialSteps{0};

int IRAM_ATTR dialPins() {
    const uint32_t pins = GPIO.in;
    return ((pins >> 4) & 1) * 2 + ((pins >> 5) & 1);
}

void IRAM_ATTR readDial() {
    const int current = dialPins();
    const int changed = dialPosition ^ current;
    if (changed == 0) return;
    if (changed == 3) {
        quarterSteps = 0;
    } else {
        quarterSteps += ((dialPosition & 1) == ((current >> 1) & 1)) ? 1 : -1;
        if (current == 0 || current == 3) {
            if (quarterSteps >= 2) dialSteps.fetch_add(1, std::memory_order_relaxed);
            if (quarterSteps <= -2) dialSteps.fetch_sub(1, std::memory_order_relaxed);
            quarterSteps = 0;
        }
    }
    dialPosition = current;
}
