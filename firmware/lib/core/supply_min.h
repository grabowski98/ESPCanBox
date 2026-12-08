// Lowest supply voltage since the start, for "stat" ("supply=13.83V (after the diode) min=9.80V").
// Logic only, no hardware: the caller samples the ADC (src/console_cmds.cpp, every SAMPLE_MS) and passes volts.
// One ADC reading is noisy, so the minimum is taken over the mean of the last AVG samples (AVG * SAMPLE_MS =
// 200 ms: shorter than a cranking dip, longer than one bad reading). Samples below validMinV (no 12 V,
// powered from USB: divider noise) are not a voltage; they reset the mean and never become the minimum.
// The same samples also give the shown voltage: the mean of the last MEAN_N samples (MEAN_N * SAMPLE_MS = 800 ms),
// so "#car", "stat" and the panel show one steady value instead of single noisy readings.
// Test: test_host/supply_usb.cpp.
#pragma once
#include <stdint.h>

class SupplyMin {
public:
    static const uint32_t SAMPLE_MS = 50;
    static const uint8_t AVG = 4;
    static const uint8_t MEAN_N = 16;

    void sample(float volts, float validMinV) {
        if (volts < validMinV) {                  // no 12 V: start the means again
            n_ = 0;
            meanN_ = 0;
            meanSum_ = 0;
            return;
        }
        if (meanN_ == MEAN_N) meanSum_ -= meanBuf_[meanPos_];
        else meanN_++;
        meanBuf_[meanPos_] = volts;
        meanSum_ += volts;
        meanPos_ = (uint8_t)((meanPos_ + 1) % MEAN_N);
        buf_[pos_] = volts;
        pos_ = (uint8_t)((pos_ + 1) % AVG);
        if (n_ < AVG) n_++;
        if (n_ < AVG) return;
        float sum = 0;
        for (uint8_t i = 0; i < AVG; i++) sum += buf_[i];
        const float mean = sum / AVG;
        if (!have_ || mean < min_) min_ = mean;
        have_ = true;
    }
    bool have() const { return have_; }
    float min() const { return min_; }
    // Shown voltage: true once MEAN_N valid samples in a row were seen (false right after 12 V appears or goes).
    bool haveMean() const { return meanN_ == MEAN_N; }
    float mean() const { return meanN_ ? meanSum_ / meanN_ : 0.0f; }

private:
    float buf_[AVG] = {0};
    uint8_t pos_ = 0;
    uint8_t n_ = 0;
    bool have_ = false;
    float min_ = 0;
    float meanBuf_[MEAN_N] = {0};
    float meanSum_ = 0;
    uint8_t meanPos_ = 0;
    uint8_t meanN_ = 0;
};
