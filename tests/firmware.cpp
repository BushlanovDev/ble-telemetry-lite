#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "baud.h"
#include "crsf.h"
#include "diagnostics.h"
#include "ota.h"

using Bytes = std::vector<uint8_t>;
static std::vector<Bytes> frames;
static void capture(const uint8_t *p, size_t n) { frames.emplace_back(p, p + n); }

static Bytes packet(Bytes payload) {
    Bytes out{0xea, uint8_t(payload.size() + 2), 0x21};
    out.insert(out.end(), payload.begin(), payload.end());
    unsigned crc = 0;
    for (size_t i = 2; i < out.size(); ++i) {
        crc ^= out[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = ((crc << 1) ^ ((crc & 128) ? 0xd5 : 0)) & 255;
    }
    out.push_back(uint8_t(crc));
    return out;
}

static void testParser() {
    CrsfParser parser(capture);
    auto feed = [&](Bytes b) {
        for (auto v: b)
            parser.feed(v, 0);
    };
    const Bytes good = packet({1, 2, 3});
    const Bytes outer = packet(good);
    const Bytes full = packet(Bytes(60, 42));
    for (size_t split = 0; split <= full.size(); ++split) {
        frames.clear();
        feed(Bytes(full.begin(), full.begin() + split));
        parser.expire(29, 115200);
        feed(Bytes(full.begin() + split, full.end()));
        feed(outer);
        assert(frames == std::vector<Bytes>({full, outer}));
    }
    frames.clear();
    feed({0xea, 12, 20, 120, 120, 0, 236, 0, 7, 2, 120, 0, 236, 0x90});
    assert(frames.size() == 1);
    for (int addr: {0xea, 0xec, 0xee, 0xc8, 0, 0x42}) {
        frames.clear();
        auto small = packet({1});
        small[0] = addr;
        feed(small);
        assert(frames.size() == size_t(addr != 0 && addr != 0x42));
    }
    frames.clear();
    feed(packet({}));
    feed({0xea, 63});
    assert(frames.empty() && parser.lengthErrors == 2);
    feed({0xea});
    feed(good);
    assert(frames.size() == 1 && frames.back() == good);
    feed(Bytes(good.begin(), good.end() - 1));
    feed(good);
    assert(frames.size() == 2 && frames.back() == good && parser.crcErrors == 1);
    feed({0xea, 62});
    feed(good);
    feed(good);
    parser.expire(29, 115200);
    assert(frames.size() == 2);
    parser.expire(30, 115200);
    assert(frames.size() == 4 && parser.resyncs == 3);
    parser.feed(0xea, 0xfffffff0);
    parser.expire(20, 1200);
    feed(Bytes(good.begin() + 1, good.end()));
    assert(frames.size() == 5);
    parser.feed(0xea, 0xfffffff0);
    parser.expire(20, 115200);
    feed(good);
    assert(frames.size() == 6);
}

static void testAuto() {
    BaudDetector d;
    d.configure(0, 0);
    d.bytes(0);
    d.frame();
    d.frame();
    d.tick(1999);
    d.bytes(2000);
    d.frame();
    assert(d.state() == BaudState::Detecting);
    d.frame();
    d.frame();
    assert(d.state() == BaudState::Locked);
    assert(savedManualRate(0, false) == 0);
    assert(savedManualRate(420000, false) == 420000);
    assert(savedManualRate(400000, true) == 0);
    assert(savedManualRate(99, false) == 0);
    d.configure(0, 0);
    d.tick(90000);
    assert(d.rate() == 115200 && d.state() == BaudState::Waiting);
    uint32_t t = 0xffffff00;
    d.bytes(t);
    const uint32_t order[] = {115200, 57600, 400000, 921600, 1870000, 3750000, 5250000};
    for (int pass = 0; pass < 2; ++pass) {
        for (auto rate: order) {
            assert(d.rate() == rate && d.state() == BaudState::Detecting);
            d.bytes(t);
            d.frame();
            d.frame();
            d.bytes(t + 1999);
            d.tick(t + 1999);
            assert(d.rate() == rate);
            t += 2000;
            d.tick(t);
        }
    }
    assert(d.rate() == 115200 && d.state() == BaudState::Failed);
    for (int i = 0; i < 60; ++i) {
        t += 1000;
        d.bytes(t);
        d.tick(t);
    }
    assert(d.state() == BaudState::Failed);
    BaudDetector late = d;
    late.tick(t + 1999);
    late.bytes(t + 2000);
    assert(late.state() == BaudState::Detecting);
    d.tick(t + 2000);
    assert(d.state() == BaudState::Waiting);
    d.bytes(t + 2200);
    d.frame();
    d.frame();
    d.frame();
    d.tick(t + 20000);
    assert(d.state() == BaudState::Locked);
    d.configure(0, 400000);
    d.bytes(0);
    d.bytes(1500);
    d.tick(2000);
    assert(d.rate() == 115200);
    d.frame();
    d.frame();
    d.tick(3500);
    assert(d.state() == BaudState::Waiting && d.rate() == 115200);
    d.bytes(4000);
    d.frame();
    d.bytes(5900);
    d.tick(6000);
    assert(d.rate() == 400000 && d.state() == BaudState::Detecting);
    d.configure(420000, 400000);
    d.bytes(10);
    d.bytes(1900);
    d.tick(2010);
    assert(d.state() == BaudState::Manual && d.rate() == 420000);
}

static void testDiagnostics() {
    Diagnostics d;
    d.rxBytes = 2500;
    d.valid = 125;
    d.recordSend(false, true);
    d.recordSend(false, false);
    assert(d.dropped == 0 && d.sent == 0);
    for (unsigned i = 0; i < 25; ++i)
        d.recordSend(true, true);
    d.recordSend(true, false);
    d.recordSend(true, false);
    assert(!d.sample(999));
    assert(d.sample(1250));
    assert(d.bytesPerSec == 2000 && d.framesPerSec == 100 && d.sentPerSec == 20);
    d.mtu = 67;
    d.clients = 1;
    char data[513];
    d.json(true, data, sizeof(data));
    assert(std::string(data).find("\"chip_temp_c\":null") != std::string::npos);
    d.temperatureC = 68.2f;
    const Diagnostics snapshot = d;
    auto length = snapshot.json(true, data, sizeof(data));
    const std::string first(data);
    assert(length == first.size() && first.find("\"mtu\":67") != std::string::npos);
    assert(first.find("clients") == std::string::npos);
    assert(first.find("\"chip_temp_c\":68.2") != std::string::npos);
    assert(d.sample(2250) && d.framesPerSec == 0 && d.dropped == 2);
    d.temperatureC = NAN;
    snapshot.json(true, data, sizeof(data));
    assert(first == data);
    snapshot.json(false, data, sizeof(data));
    assert(std::string(data).find("\"chip_temp_c\":68.2") != std::string::npos);
    assert(std::string(data).find("\"chip\":") == std::string::npos);
    assert(std::string(data).find("\"clients\":1") != std::string::npos);
    assert(std::string(data).find("mtu") == std::string::npos);
    d.json(false, data, sizeof(data));
    assert(std::string(data).find("\"chip_temp_c\":null") != std::string::npos);
    d.crcErrors = d.lengthErrors = d.resyncs = d.overflows = d.freeHeap = d.dropped = UINT32_MAX;
    d.bytesPerSec = d.framesPerSec = d.sentPerSec = UINT32_MAX;
    d.sample(0xffffff00);
    assert(d.sample(1000) && d.uptimeMs > UINT32_MAX);
    d.bytesPerSec = d.framesPerSec = d.sentPerSec = UINT32_MAX;
    d.uptimeMs = UINT64_MAX;
    d.mtu = UINT16_MAX;
    d.baud = UINT32_MAX;
    d.temperatureC = 125.0f;
    length = d.json(true, data, sizeof(data));
    assert(length > 0 && length <= 512 && data[length - 1] == '}');
    assert(d.json(true, data, 20) == 0);
    length = d.json(false, data, sizeof(data));
    assert(length > 0 && length <= 512 && data[length - 1] == '}');
}

struct Flash : OtaWriter {
    Bytes written;
    int fail = 0, begins = 0, ends = 0, aborts = 0;
    bool unknown = false;

    bool begin(size_t size) override {
        ++begins;
        unknown = !size;
        return fail != 1;
    }

    size_t write(uint8_t *p, size_t n) override {
        if ((written.empty() && fail == 2) || (!written.empty() && fail == 3))
            return n - 1;
        written.insert(written.end(), p, p + n);
        return n;
    }

    bool end(bool partial) override {
        ++ends;
        assert(partial == unknown);
        return fail != 4;
    }

    void abort() override { ++aborts; }
};

static void testOta() {
    int a, b;
    Bytes image(80, 0);
    image[0] = 0xe9;
    image[12] = 5;
    image[32] = 0x32;
    image[33] = 0x54;
    image[34] = 0xcd;
    image[35] = 0xab;
    for (size_t split = 1; split <= image.size(); ++split) {
        Flash f;
        OtaUpload u(f);
        assert(u.finish(&a).status == 400);
        assert(u.start(&a, 5, split % 2 ? "80" : nullptr));
        u.chunk(&a, 0, image.data(), split, false);
        if (split < 36)
            assert(!f.begins);
        assert(!u.start(&b, 5, "80"));
        assert(u.finish(&b).status == 409);
        u.disconnect(&b);
        u.chunk(&a, split, image.data() + split, 80 - split, true);
        u.verifySize(&b, "1234");
        u.verifySize(&a, "80");
        assert(u.finish(&a).status == 200);
        assert(f.written == image && f.ends == 1 && f.aborts == 0);
        assert(u.finish(&a).status != 200);
    }
    for (int failure = 1; failure <= 4; ++failure) {
        Flash f;
        f.fail = failure;
        OtaUpload u(f);
        u.start(&a, 5, "80");
        u.chunk(&a, 0, image.data(), 80, true);
        assert(u.finish(&a).status == 500);
        assert(f.ends == (failure == 4));
    }
    for (auto size: {"0", "-1", "80x", "81", "79", "", "429496729600"}) {
        Flash f;
        OtaUpload u(f);
        u.start(&a, 5, size);
        u.chunk(&a, 0, image.data(), 80, true);
        assert(u.finish(&a).status == 400 && f.ends == 0);
        Flash late;
        OtaUpload multipart(late);
        multipart.start(&a, 5, nullptr);
        multipart.chunk(&a, 0, image.data(), 80, true);
        multipart.verifySize(&a, "80");
        multipart.verifySize(&a, size);
        assert(multipart.finish(&a).status == 400 && late.ends == 0 && late.aborts == 1);
    }
    for (int offset: {0, 12, 13, 32, 35}) {
        Flash f;
        OtaUpload u(f);
        auto invalid = image;
        invalid[offset] ^= 1;
        u.start(&a, 5, nullptr);
        u.chunk(&a, 0, invalid.data(), 80, true);
        assert(u.finish(&a).status == 400 && !f.begins);
    }
    Flash f;
    OtaUpload u(f);
    u.start(&a, 5, nullptr);
    u.chunk(&a, 0, image.data(), 35, true);
    assert(u.finish(&a).status == 400 && !f.begins);
    u.start(&a, 5, nullptr);
    u.chunk(&a, 0, image.data(), 40, false);
    u.chunk(&a, 41, image.data() + 41, 39, true);
    assert(u.finish(&a).status == 400 && f.aborts == 1);
    u.start(&a, 5, nullptr);
    u.chunk(&a, 0, image.data(), 40, false);
    u.disconnect(&a);
    assert(f.aborts == 2);
    u.start(&b, 5, nullptr);
    u.disconnect(&a);
    u.chunk(&b, 0, image.data(), 80, true);
    assert(u.finish(&b).status == 200 && f.ends == 1);
}

static void checkImage(const char *path, uint16_t chip, bool app) {
    FILE *f = fopen(path, "rb");
    assert(f);
    uint8_t header[36];
    assert(fread(header, 1, sizeof(header), f) == sizeof(header));
    fclose(f);
    assert(header[0] == 0xe9 && header[12] == chip);
    assert((OtaUpload::checkHeader(header, sizeof(header), chip) == nullptr) == app);
    assert(OtaUpload::checkHeader(header, sizeof(header), chip == 5 ? 9 : 5));
}

int main(int argc, char **argv) {
    if (argc > 1) {
        assert(argc == 5);
        checkImage(argv[1], 5, true);
        checkImage(argv[2], 5, false);
        checkImage(argv[3], 9, true);
        checkImage(argv[4], 9, false);
        puts("Image checks passed");
    }
    testOta();
    testDiagnostics();
    testAuto();
    testParser();
    puts("Firmware tests passed");
}
