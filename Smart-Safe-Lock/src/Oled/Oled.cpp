#include "Oled.hpp"
#include "../CFG.h"
#include "../App/Communication/Communication.hpp"
#include "../SchMgr/I2c.hpp"
#include "../SchMgr/SchMgr.hpp"
#include <Wire.h>
#include <string.h>
#include <stdio.h>

namespace
{
constexpr uint8_t Width = 128;
constexpr uint8_t TextWidth = 21;
constexpr uint8_t Chunk = 16;

constexpr uint8_t letters[][5] = {
    {0x7e,0x11,0x11,0x11,0x7e}, {0x7f,0x49,0x49,0x49,0x36}, {0x3e,0x41,0x41,0x41,0x22},
    {0x7f,0x41,0x41,0x22,0x1c}, {0x7f,0x49,0x49,0x49,0x41}, {0x7f,0x09,0x09,0x09,0x01},
    {0x3e,0x41,0x49,0x49,0x7a}, {0x7f,0x08,0x08,0x08,0x7f}, {0x00,0x41,0x7f,0x41,0x00},
    {0x20,0x40,0x41,0x3f,0x01}, {0x7f,0x08,0x14,0x22,0x41}, {0x7f,0x40,0x40,0x40,0x40},
    {0x7f,0x02,0x0c,0x02,0x7f}, {0x7f,0x04,0x08,0x10,0x7f}, {0x3e,0x41,0x41,0x41,0x3e},
    {0x7f,0x09,0x09,0x09,0x06}, {0x3e,0x41,0x51,0x21,0x5e}, {0x7f,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31}, {0x01,0x01,0x7f,0x01,0x01}, {0x3f,0x40,0x40,0x40,0x3f},
    {0x1f,0x20,0x40,0x20,0x1f}, {0x3f,0x40,0x38,0x40,0x3f}, {0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}
};
constexpr uint8_t star[] = {0x14,0x08,0x3e,0x08,0x14};
constexpr uint8_t question[] = {0x02,0x01,0x51,0x09,0x06};
constexpr uint8_t slash[] = {0x20,0x10,0x08,0x04,0x02};
constexpr uint8_t digits[][5] = {
    {0x3e,0x51,0x49,0x45,0x3e}, {0x00,0x42,0x7f,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4b,0x31},
    {0x18,0x14,0x12,0x7f,0x10}, {0x27,0x45,0x45,0x45,0x39},
    {0x3c,0x4a,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1e}
};

char lines[4][TextWidth + 1];
uint8_t page;
uint8_t column;
uint32_t lastChunk;
uint8_t dirtyPages;

bool send(uint8_t type, const uint8_t *bytes, size_t size)
{
    const I2cGuard guard;
    if (!guard)
        return false;
    Wire.beginTransmission(OledAddress);
    Wire.write(type);
    Wire.write(bytes, size);
    return Wire.endTransmission() == 0;
}

uint8_t columnBits(char character, uint8_t offset)
{
    if (offset == 5)
        return 0;
    if (character >= 'A' && character <= 'Z')
        return letters[character - 'A'][offset];
    if (character >= '0' && character <= '9')
        return digits[character - '0'][offset];
    if (character == '_')
        return 0x40;
    if (character == ':')
        return offset == 2 ? 0x24 : 0;
    if (character == '?')
        return question[offset];
    if (character == '/')
        return slash[offset];
    return character == '*' ? star[offset] : 0;
}

bool Oled_Init()
{
    // SSD1306, 128x64, internal charge pump, page addressing.
    constexpr uint8_t init[] = {0xae, 0xd5, 0x80, 0xa8, 0x3f, 0xd3, 0x00, 0x40,
                                0x8d, 0x14, 0x20, 0x02, 0xa1, 0xc8, 0xda, 0x12,
                                0x81, 0x7f, 0xd9, 0xf1, 0xdb, 0x40, 0xa4, 0xa6,
                                0x2e, 0xaf};
    dirtyPages = 0xff;
    page = 0;
    column = 0;
    return send(0x00, init, sizeof(init));
}

void Oled_SetLines(const char *const (&text)[4])
{
    for (uint8_t line = 0; line < 4; ++line)
    {
        if (strncmp(lines[line], text[line], TextWidth) == 0)
            continue;
        strncpy(lines[line], text[line], TextWidth);
        const uint8_t textPage = 1 + line;
        dirtyPages |= 1U << textPage;
        if (page == textPage)
            column = 0;
    }
}

bool Oled_Update(uint32_t now)
{
    if (!dirtyPages || now - lastChunk < Cfg::OledChunkMs)
        return true;

    if (column == 0)
    {
        // Update text first. Blank the unused pages in the background.
        for (page = 1; page <= 4 && !(dirtyPages & (1U << page)); ++page) {}
        if (page > 4)
            for (page = 0; !(dirtyPages & (1U << page)); ++page) {}
    }
    lastChunk = now;
    const uint8_t address[] = {static_cast<uint8_t>(0xb0 | page),
                               static_cast<uint8_t>(column & 0x0f),
                               static_cast<uint8_t>(0x10 | (column >> 4))};
    uint8_t pixels[Chunk] = {};
    if (page >= 1 && page <= 4)
    {
        const char *line = lines[page - 1];
        for (uint8_t i = 0; i < Chunk; ++i)
        {
            const uint8_t x = column + i;
            if (x / 6 < TextWidth)
                pixels[i] = columnBits(line[x / 6], x % 6);
        }
    }

    if (!send(0x00, address, sizeof(address)) || !send(0x40, pixels, sizeof(pixels)))
        return false;

    column += Chunk;
    if (column == Width)
    {
        column = 0;
        dirtyPages &= ~(1U << page);
    }
    return true;
}

void render(const Snapshot &s)
{
    char pin[TextWidth + 1] = "ENTER PIN: ____";
    char cursor[] = "               ";
    char detail[TextWidth + 1];
    const char *rows[4] = {"", "", "", ""};
    if (s.safety.latched || s.safe.state == SafeState::TAMPER_ALARM)
    {
        rows[0] = "TAMPER ALARM";
        switch (s.tamperReason())
        {
            case TamperReason::FAILED_ATTEMPTS: rows[1] = "3 WRONG PIN"; break;
            case TamperReason::SHOCK: rows[1] = "SHOCK DETECTED"; break;
            case TamperReason::I2C_MPU: rows[1] = "MPU WIRE CUT"; break;
            case TamperReason::I2C_OLED: rows[1] = "OLED WIRE CUT"; break;
            case TamperReason::LDR_WIRE: rows[1] = "LDR WIRE CUT"; break;
            case TamperReason::NONE: rows[1] = "ALARM LATCHED"; break;
        }
        snprintf(detail, sizeof(detail), "WAIT %luS", static_cast<unsigned long>(s.safe.alarmSeconds()));
        rows[2] = detail;
        if (s.safety.active)
            rows[3] = "FAULT ACTIVE";
    }
    else if (s.safe.state == SafeState::UNLOCKED)
        rows[0] = s.angle == Cfg::ServoUnlockAngle && s.safety.unlock ? "UNLOCKED" : "LOCKED";
    else if (s.safe.state == SafeState::AMBIENT_CHECK)
        rows[0] = "CHECKING SENSOR";
    else if (s.safe.state == SafeState::PIN_ENTRY)
    {
        for (unsigned i = 0; i < Cfg::PIN_LENGTH; ++i)
            if (s.safe.mask & (1U << i))
                pin[11 + i] = i == s.safe.cursor && s.safe.selected <= 9 ?
                              '0' + s.safe.selected : '*';
        cursor[11 + s.safe.cursor] = '_';
        rows[0] = pin;
        rows[1] = cursor;
        if (s.safe.denied)
            rows[2] = "ACCESS DENIED";
        else if (s.safe.attempts > 0)
        {
            snprintf(detail, sizeof(detail), "TRIES %u/%u", unsigned(s.safe.attempts), unsigned(Cfg::MaxFailedAttempts));
            rows[2] = detail;
        }
    }
    else
    {
        rows[0] = "LOCKED";
        if (!Cfg::CanAuthenticate)
            rows[1] = "LOCKED TEST MODE";
        else if (s.sensors.warming)
            rows[1] = "PIR WARMING UP";
        else if (s.safe.booting && s.sensors.ldr.source != BaselineSource::Missing)
            rows[1] = "INITIALIZING";
        else if (s.sensors.ldr.source != BaselineSource::Missing)
            rows[1] = "WAITING FOR PRESENCE";
        if (s.sensors.ldr.source == BaselineSource::Missing)
            rows[3] = "LDR NOT READY";
        else if (s.sensors.ldr.showFallbackNotice)
            rows[3] = "LDR CAL?";
    }
    Oled_SetLines(rows);
}

void task(void *)
{
    Comm_Listen(Worker::Oled);
    bool online = false;
    unsigned failures = 0;
    uint32_t lastAttempt = millis() - 250;
    for (;;)
    {
        const uint32_t now = millis();
        const auto snapshot = Comm_Read();
        if (online && !snapshot.sensors.oledAck)
        {
            online = false;
            Comm_Oled(false);
        }
        if (!online && snapshot.sensors.oledAck && now - lastAttempt >= 250)
        {
            lastAttempt = now;
            online = Oled_Init();
            Comm_Oled(online);
            if (!online && ++failures >= 2)
                Comm_Fault(Fault::OledDriver, true);
        }
        if (online)
        {
            render(snapshot);
            if (!Oled_Update(now))
            {
                online = false;
                Comm_Oled(false);
                if (++failures >= 2)
                    Comm_Fault(Fault::OledDriver, true);
            }
            else if (!dirtyPages)
            {
                failures = 0;
                Comm_Fault(Fault::OledDriver, false);
            }
        }
        const uint32_t wait = online && dirtyPages ? Cfg::OledChunkMs : 250;
        ulTaskNotifyTake(pdTRUE, online && !dirtyPages ? portMAX_DELAY : pdMS_TO_TICKS(wait));
    }
}
}

bool Oled_Start() { return Sch_Start("OLED", task, 4096, 3, 1); }
