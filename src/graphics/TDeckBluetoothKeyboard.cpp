#include "configuration.h"

#if HAS_TFT && defined(ARCH_ESP32) && defined(VIEW_320x240) && !MESHTASTIC_EXCLUDE_BLUETOOTH

#include "concurrency/OSThread.h"
#include "graphics/TDeckBluetoothKeyboard.h"
#include "host/ble_gap.h"
#include "main.h"
#include <BLEDevice.h>
#include <BLESecurity.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <atomic>
#include <climits>

namespace
{
constexpr char HID_SERVICE[] = "1812";
constexpr char REPORT_MAP[] = "2A4B";
constexpr char HID_INFO[] = "2A4A";
constexpr char INPUT_REPORT[] = "2A4D";
constexpr char DEVICE_NAME[] = "T-Deck Keyboard";

BLEServer *server;
BLECharacteristic *inputReport;
std::atomic<bool> connected{false};
std::atomic<uint32_t> connections{0};
std::atomic<uint16_t> connectionHandle{BLE_HS_CONN_HANDLE_NONE};

class Callbacks : public BLEServerCallbacks
{
    void onConnect(BLEServer *, ble_gap_conn_desc *desc) override
    {
        connectionHandle = desc->conn_handle;
        connected = true;
        ++connections;
    }
    void onDisconnect(BLEServer *, ble_gap_conn_desc *) override
    {
        connected = false;
        connectionHandle = BLE_HS_CONN_HANDLE_NONE;
        BLEDevice::startAdvertising();
    }
};

class Runtime final : public concurrency::OSThread
{
  public:
    Runtime() : OSThread("TDeckHID") {}
    void requestStart()
    {
        state = 1;
        setIntervalFromNow(0);
    }
    void requestStop()
    {
        state = state == 1 ? 0 : state == 2 ? 3 : state;
        setIntervalFromNow(0);
    }
    bool active() const { return state == 2 || state == 3; }

  protected:
    int32_t runOnce() override
    {
        if (state == 1) {
            if (!esp32BluetoothLend()) {
                state = 0;
                return INT32_MAX;
            }
            LOG_INFO("T-Deck HID: Bluetooth lent; heap=%u stack=%u", (unsigned)ESP.getFreeHeap(),
                     (unsigned)uxTaskGetStackHighWaterMark(nullptr));
            auto *ref = new BLEDescriptor("2908", 2);
            uint8_t reportRef[] = {1, 1};
            ref->setValue(reportRef, sizeof(reportRef));
            LOG_INFO("T-Deck HID: report descriptor ready; heap=%u", (unsigned)ESP.getFreeHeap());
            BLEDevice::init(DEVICE_NAME);
            LOG_INFO("T-Deck HID: NimBLE initialized; heap=%u", (unsigned)ESP.getFreeHeap());
            BLESecurity security;
            security.setCapability(ESP_IO_CAP_NONE);
            security.setAuthenticationMode(true, false, false);
            server = BLEDevice::createServer();
            LOG_INFO("T-Deck HID: GATT server created; heap=%u", (unsigned)ESP.getFreeHeap());
            static Callbacks callbacks;
            server->setCallbacks(&callbacks);
            BLEService *service = server->createService(HID_SERVICE);
            auto *map = service->createCharacteristic(REPORT_MAP, BLECharacteristic::PROPERTY_READ);
            static uint8_t reportMap[] = {0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15,
                                          0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x95, 0x01, 0x75, 0x08,
                                          0x81, 0x01, 0x95, 0x05, 0x75, 0x01, 0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x91,
                                          0x02, 0x95, 0x01, 0x75, 0x03, 0x91, 0x01, 0x95, 0x06, 0x75, 0x08, 0x15, 0x00,
                                          0x25, 0x65, 0x05, 0x07, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00, 0xC0};
            map->setValue(reportMap, sizeof(reportMap));
            auto *info = service->createCharacteristic(HID_INFO, BLECharacteristic::PROPERTY_READ);
            static uint8_t hidInfo[] = {0x11, 0x01, 0x00, 0x02};
            info->setValue(hidInfo, sizeof(hidInfo));
            inputReport = service->createCharacteristic(INPUT_REPORT,
                                                        BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
            static uint8_t empty[8] = {};
            inputReport->setValue(empty, sizeof(empty));
            inputReport->addDescriptor(ref);
            if (!service->start()) {
                LOG_ERROR("T-Deck HID: GATT service start failed");
                BLEDevice::deinit(false);
                server = nullptr;
                inputReport = nullptr;
                esp32BluetoothReturn();
                state = 0;
                return INT32_MAX;
            }
            LOG_INFO("T-Deck HID: GATT service started; heap=%u", (unsigned)ESP.getFreeHeap());
            auto *adv = BLEDevice::getAdvertising();
            adv->addServiceUUID(HID_SERVICE);
            if (!adv->start()) {
                LOG_ERROR("T-Deck HID: advertising start failed");
                BLEDevice::deinit(false);
                server = nullptr;
                inputReport = nullptr;
                esp32BluetoothReturn();
                state = 0;
                return INT32_MAX;
            }
            LOG_INFO("T-Deck HID: advertising; heap=%u", (unsigned)ESP.getFreeHeap());
            state = 2;
        } else if (state == 3) {
            if (connected && server) {
                server->disconnect(connectionHandle.load());
                for (uint8_t wait = 0; wait < 20 && connected; ++wait)
                    delay(10);
            }
            BLEDevice::deinit(false);
            server = nullptr;
            inputReport = nullptr;
            connected = false;
            esp32BluetoothReturn();
            state = 0;
        }
        return INT32_MAX;
    }

  private:
    volatile uint8_t state = 0;
};

Runtime *runtime = nullptr;

uint8_t usage(uint32_t key, uint8_t &modifier)
{
    modifier = 0;
    if (key >= 'a' && key <= 'z')
        return 0x04 + key - 'a';
    if (key >= 'A' && key <= 'Z') {
        modifier = 2;
        return 0x04 + key - 'A';
    }
    if (key >= '1' && key <= '9')
        return 0x1e + key - '1';
    if (key == '0')
        return 0x27;
    switch (key) {
    case ' ':
        return 0x2c;
    case '\n':
    case '\r':
        return 0x28;
    case 8:
        return 0x2a;
    case '\t':
        return 0x2b;
    case '-':
        return 0x2d;
    case '_':
        modifier = 2;
        return 0x2d;
    case '=':
        return 0x2e;
    case '+':
        modifier = 2;
        return 0x2e;
    case '[':
        return 0x2f;
    case '{':
        modifier = 2;
        return 0x2f;
    case ']':
        return 0x30;
    case '}':
        modifier = 2;
        return 0x30;
    case '\\':
        return 0x31;
    case '|':
        modifier = 2;
        return 0x31;
    case ';':
        return 0x33;
    case ':':
        modifier = 2;
        return 0x33;
    case '\'':
        return 0x34;
    case '"':
        modifier = 2;
        return 0x34;
    case '`':
        return 0x35;
    case '~':
        modifier = 2;
        return 0x35;
    case ',':
        return 0x36;
    case '<':
        modifier = 2;
        return 0x36;
    case '.':
        return 0x37;
    case '>':
        modifier = 2;
        return 0x37;
    case '/':
        return 0x38;
    case '?':
        modifier = 2;
        return 0x38;
    case '!':
        modifier = 2;
        return 0x1e;
    case '@':
        modifier = 2;
        return 0x1f;
    case '#':
        modifier = 2;
        return 0x20;
    case '$':
        modifier = 2;
        return 0x21;
    case '%':
        modifier = 2;
        return 0x22;
    case '^':
        modifier = 2;
        return 0x23;
    case '&':
        modifier = 2;
        return 0x24;
    case '*':
        modifier = 2;
        return 0x25;
    case '(':
        modifier = 2;
        return 0x26;
    case ')':
        modifier = 2;
        return 0x27;
    case 0x13:
        return 0x4f;
    case 0x14:
        return 0x50;
    case 0x11:
        return 0x52;
    case 0x12:
        return 0x51;
    default:
        return 0;
    }
}
} // namespace

namespace TDeckBluetoothKeyboard
{
void start()
{
    if (!runtime)
        runtime = new Runtime();
    runtime->requestStart();
}
void stop()
{
    if (runtime)
        runtime->requestStop();
}
bool isActive()
{
    return runtime && runtime->active();
}
bool isConnected()
{
    return connected;
}
uint32_t connectionCount()
{
    return connections;
}
void sendKey(uint32_t key)
{
    if (!connected || !inputReport)
        return;
    uint8_t modifier = 0;
    uint8_t code = usage(key, modifier);
    if (!code)
        return;
    uint8_t report[8] = {modifier, 0, code, 0, 0, 0, 0, 0};
    inputReport->setValue(report, sizeof(report));
    inputReport->notify();
    report[0] = report[2] = 0;
    inputReport->setValue(report, sizeof(report));
    inputReport->notify();
}
} // namespace TDeckBluetoothKeyboard

#endif

#if !(HAS_TFT && defined(ARCH_ESP32) && defined(VIEW_320x240) && !MESHTASTIC_EXCLUDE_BLUETOOTH)
namespace TDeckBluetoothKeyboard
{
void start() {}
void stop() {}
bool isActive()
{
    return false;
}
bool isConnected()
{
    return false;
}
uint32_t connectionCount()
{
    return 0;
}
void sendKey(uint32_t) {}
} // namespace TDeckBluetoothKeyboard
#endif
