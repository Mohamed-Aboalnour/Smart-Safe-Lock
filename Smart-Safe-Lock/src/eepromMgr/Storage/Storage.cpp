#include "Storage.hpp"
#include "StorageRecord.hpp"
#include "../../CFG.h"
#include "../../App/Communication/Communication.hpp"
#include "../../SchMgr/SchMgr.hpp"
#include <freertos/queue.h>
#include <Preferences.h>
#include <atomic>

namespace
{
constexpr char StateKey[] = "safe_state";
constexpr char AttemptsKey[] = "failed_attempts";
constexpr char TamperKey[] = "tamper_alert";
constexpr char ReasonKey[] = "tamper_reason";
constexpr char BaselineKey[] = "ldr_base";
constexpr char JournalKey[] = "pending";
constexpr char PriorKey[] = "safe-v2";
constexpr char LegacyKey[] = "security";
constexpr uint16_t NoBaseline = 0x0fff;
Preferences preferences;
QueueHandle_t requests, replies;
Security stored, requested;
std::atomic<uint32_t> issued{0}, committed{0};
uint32_t persisted;
bool failed;

struct Request { Security record; uint32_t sequence; };

bool writeKeys(const Security &record)
{
    return preferences.putUChar(StateKey, static_cast<uint8_t>(record.state)) == 1 &&
           preferences.putUChar(AttemptsKey, record.attempts) == 1 &&
           preferences.putBool(TamperKey, record.tamper) == 1 &&
           preferences.putUChar(ReasonKey, static_cast<uint8_t>(record.tamperReason)) == 1 &&
           preferences.putShort(BaselineKey, record.baseline) == sizeof(record.baseline);
}

bool write(const Security &record)
{
    // Preferences commits each key separately. Replay this durable record after an interrupted write.
    return preferences.putUInt(JournalKey, StorageRecord_Pack(record)) == sizeof(uint32_t) &&
           writeKeys(record) && preferences.remove(JournalKey);
}

bool replay(Security &record)
{
    return StorageRecord_Unpack(preferences.getUInt(JournalKey, UINT32_MAX), record) &&
           writeKeys(record) && preferences.remove(JournalKey);
}

bool migrate(Security &record)
{
    if (preferences.isKey(PriorKey))
    {
        const uint32_t data = preferences.getUInt(PriorKey, UINT32_MAX);
        if ((data & 0xff003000U) != 0xa7000000U)
            return false;
        record.attempts = data >> 16;
        record.tamper = data & 0xc000U; // The old lockout also becomes a timed alarm.
        const uint16_t baseline = data & NoBaseline;
        record.baseline = baseline == NoBaseline ? -1 : baseline;
    }
    else if (preferences.isKey(LegacyKey))
    {
        const uint16_t data = preferences.getUShort(LegacyKey, UINT16_MAX);
        const uint8_t lock = (data >> 2) & 3;
        if ((data & 0xf3U) != 0x51U || lock > 2)
            return false;
        record.attempts = data >> 8;
        record.tamper = lock != 0;
    }
    if (!StorageRecord_Valid(record))
        return false;
    StorageRecord_Normalize(record, true);
    return write(record);
}

bool restore(Security &record)
{
    if (preferences.isKey(JournalKey))
    {
        if (!replay(record))
            return false;
    }
    else if (preferences.isKey(StateKey) || preferences.isKey(AttemptsKey) ||
             preferences.isKey(TamperKey) || preferences.isKey(BaselineKey) ||
             preferences.isKey(ReasonKey))
    {
        record.state = static_cast<StoredState>(preferences.getUChar(StateKey, UINT8_MAX));
        record.attempts = preferences.getUChar(AttemptsKey, UINT8_MAX);
        const uint8_t tamper = preferences.getUChar(TamperKey, UINT8_MAX);
        record.tamper = tamper == 1;
        const bool legacy = !preferences.isKey(ReasonKey);
        if (!legacy)
            record.tamperReason = static_cast<TamperReason>(preferences.getUChar(ReasonKey, UINT8_MAX));
        record.baseline = preferences.getShort(BaselineKey, INT16_MIN);
        if (tamper > 1 || !StorageRecord_Valid(record))
            return false;
        StorageRecord_Normalize(record, legacy);
        if (legacy && !write(record))
            return false;
    }
    else if (!migrate(record))
        return false;

    // Normal keys take precedence if power failed after migration but before cleanup.
    return !preferences.isKey(PriorKey) || preferences.remove(PriorKey);
}

void task(void *)
{
    bool healthy = true;
    Request request;
    for (;;)
    {
        xQueueReceive(requests, &request, portMAX_DELAY);
        if (healthy && !(request.record == stored))
        {
            healthy = write(request.record);
            if (healthy)
                stored = request.record;
        }
        if (healthy)
        {
            xQueueOverwrite(replies, &request.sequence);
            committed.store(request.sequence);
        }
        else
            Comm_Fault(Fault::Storage, true);
        Comm_Wake(Worker::Fsm);
    }
}
}

bool Storage_Begin(Security &restored)
{
    if (!preferences.begin(Cfg::StorageNamespace, false) || !restore(restored))
        return false;
    requests = xQueueCreate(1, sizeof(Request));
    replies = xQueueCreate(1, sizeof(uint32_t));
    requested = stored = restored;
    return requests && replies;
}
bool Storage_Start() { return Sch_Start("Storage", task, 4096, 3, 0); }

bool Storage_Offer(const Security &record)
{
    if (record == requested)
        return true;
    if (failed || !requests)
        return false;
    const Request request = {record, ++issued};
    if (xQueueOverwrite(requests, &request) != pdTRUE)
    {
        failed = true;
        return false;
    }
    requested = record;
    return true;
}
bool Storage_Ready()
{
    if (!replies || failed)
        return false;
    xQueueReceive(replies, &persisted, 0);
    return issued == persisted;
}
bool Storage_WritePending() { return issued.load() != committed.load(); }
