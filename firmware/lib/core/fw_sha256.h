// SHA-256 (FIPS 180-4) without hardware and without allocation: checks a firmware image received over the
// USB console (usb_ota.h) against the hash sent by the host before the image. The same code runs on the
// device and in the host test (test_host/usb_ota.cpp checks the standard test vectors).
//
// Speed is not critical: one image (about 1.5 MB) is hashed once, 512 bytes per console line.
#pragma once
#include <stddef.h>
#include <stdint.h>

class Sha256 {
public:
    static const size_t DIGEST = 32;

    Sha256() { reset(); }
    void reset();
    void update(const uint8_t* data, size_t len);
    // Writes the 32-byte digest. The object must be reset() before it is used again.
    void finish(uint8_t out[DIGEST]);

private:
    void block(const uint8_t* p);

    uint32_t h_[8];
    uint8_t buf_[64];
    size_t fill_ = 0;
    uint64_t total_ = 0;        // bytes fed so far
};
