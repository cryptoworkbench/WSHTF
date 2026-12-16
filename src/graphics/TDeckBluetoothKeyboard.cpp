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
#include <esp_heap_caps.h>
#include <esp_mac.h>

namespace
{
constexpr char HID_SERVICE[] = "1812";
constexpr char REPORT_MAP[] = "2A4B";
constexpr char HID_INFO[] = "2A4A";
constexpr char INPUT_REPORT[] = "2A4D";
constexpr char DEVICE_NAME[] = "T-Deck Keyboard";

BLEServer *server;
BLECharacteristic *inputReport;
constexpr int SLOTS = 2; // CONFIG_BT_NIMBLE_MAX_CONNECTIONS (t-deck platformio.ini)
std::atomic<bool> connected{false};
std::atomic<uint32_t> connections{0}; // live links
std::atomic<bool> failed{false};
// The handle of the link using slot i. Every slot advertises as "T-Deck Keyboard": both links share
// one address, and a computer renames its entry to whatever that address advertises
uint16_t slotHandle[SLOTS] = {BLE_HS_CONN_HANDLE_NONE, BLE_HS_CONN_HANDLE_NONE};
// Advertising is never touched from the GAP callbacks (that broke the link being set up):
// they only ask for it, and the Runtime thread does it once readvertiseAt has passed
std::atomic<bool> readvertise{false};
std::atomic<uint32_t> readvertiseAt{0};

void askReadvertise(uint32_t delayMs)
{
    readvertiseAt = millis() + delayMs;
    readvertise = true;
}

int freeSlot()
{
    for (int i = 0; i < SLOTS; i++)
        if (slotHandle[i] == BLE_HS_CONN_HANDLE_NONE)
            return i;
    return -1;
}

void clearSlots()
{
    for (int i = 0; i < SLOTS; i++)
        slotHandle[i] = BLE_HS_CONN_HANDLE_NONE;
    connections = 0;
    connected = false;
}

// Advertise for the next computer while a slot is free, not at all when every slot is taken
void advertiseNext()
{
    auto *adv = BLEDevice::getAdvertising();
    adv->stop();
    int slot = freeSlot();
    if (slot < 0)
        return;
    if (!adv->start())
        LOG_WARN("T-Deck HID: advertising for link %d failed", slot + 1);
    else
        LOG_INFO("T-Deck HID: advertising for link %d", slot + 1);
}

class Callbacks : public BLEServerCallbacks
{
    void onConnect(BLEServer *, ble_gap_conn_desc *desc) override
    {
        int slot = freeSlot();
        if (slot >= 0)
            slotHandle[slot] = desc->conn_handle;
        connected = true;
        ++connections;
        LOG_INFO("T-Deck HID: connected as link %d, %u now", slot + 1, (unsigned)connections);
        // for the next computer, once this link is up: 3 s after encryption, or after 10 s without it
        askReadvertise(10000);
    }
    void onDisconnect(BLEServer *, ble_gap_conn_desc *desc) override
    {
        if (connections > 0)
            --connections;
        connected = connections > 0;
        for (int i = 0; desc && i < SLOTS; i++)
            if (slotHandle[i] == desc->conn_handle)
                slotHandle[i] = BLE_HS_CONN_HANDLE_NONE;
        askReadvertise(300);
    }
};

// Our own, so Meshtastic's phone-pairing callbacks don't run for the keyboard's links
class SecurityCallbacks : public BLESecurityCallbacks
{
    uint32_t onPassKeyRequest() override { return 0; }
    void onPassKeyNotify(uint32_t) override {}
    bool onSecurityRequest() override { return true; }
    bool onConfirmPIN(uint32_t) override { return true; }
    void onAuthenticationComplete(ble_gap_conn_desc *desc, int status) override
    {
        bool ok = status == 0 && desc && desc->sec_state.encrypted;
        failed = !ok;
        if (ok) {
            LOG_INFO("T-Deck HID: link encrypted, bonded=%d", desc->sec_state.bonded);
            if (readvertise)
                askReadvertise(3000);
        } else
            LOG_WARN("T-Deck HID: pairing/encryption failed, status=%d", status);
    }
};

// A random static address of the keyboard's own, fixed per T-Deck (from its MAC), so a computer's
// keyboard pairing never meets Meshtastic's GATT database on the public address
bool useKeyboardAddress()
{
    uint8_t mac[6] = {};
    if (esp_read_mac(mac, ESP_MAC_BT) != ESP_OK)
        return false;
    uint8_t addr[6]; // NimBLE order: least significant byte first
    for (int i = 0; i < 6; i++)
        addr[i] = mac[5 - i];
    addr[0] ^= 0x4b; // differ from the public address
    addr[5] |= 0xc0; // the two top bits set: a random static address
    return BLEDevice::setOwnAddr(addr) && BLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM);
}

// Back to the public address before handing the stack back to Meshtastic
void shutdownStack()
{
    BLEDevice::setOwnAddrType(BLE_OWN_ADDR_PUBLIC);
    BLEDevice::deinit(false);
}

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
            if (!useKeyboardAddress())
                LOG_WARN("T-Deck HID: own address not set, using the public one");
            clearSlots();
            readvertise = false;
            failed = false;
            static SecurityCallbacks securityCallbacks;
            BLEDevice::setSecurityCallbacks(&securityCallbacks);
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
                shutdownStack();
                server = nullptr;
                inputReport = nullptr;
                esp32BluetoothReturn();
                state = 0;
                return INT32_MAX;
            }
            LOG_INFO("T-Deck HID: GATT service started; heap=%u", (unsigned)ESP.getFreeHeap());
            LOG_INFO("T-Deck HID: before advertising; internal free=%u largest=%u",
                     (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
            auto *adv = BLEDevice::getAdvertising();
            adv->addServiceUUID(HID_SERVICE);
            adv->setName(DEVICE_NAME);
            if (!adv->start()) {
                LOG_ERROR("T-Deck HID: advertising start failed");
                shutdownStack();
                server = nullptr;
                inputReport = nullptr;
                esp32BluetoothReturn();
                state = 0;
                return INT32_MAX;
            }
            LOG_INFO("T-Deck HID: advertising; heap=%u", (unsigned)ESP.getFreeHeap());
            state = 2;
            return 250;
        } else if (state == 2) {
            if (readvertise && (int32_t)(millis() - readvertiseAt.load()) >= 0) {
                readvertise = false;
                advertiseNext();
            }
            return 250;
        } else if (state == 3) {
            readvertise = false;
            if (connected && server) {
                BLEDevice::getAdvertising()->stop();
                for (int i = 0; i < SLOTS; i++)
                    if (slotHandle[i] != BLE_HS_CONN_HANDLE_NONE)
                        server->disconnect(slotHandle[i]);
                for (uint8_t wait = 0; wait < 30 && connected; ++wait)
                    delay(10);
            }
            shutdownStack();
            server = nullptr;
            inputReport = nullptr;
            clearSlots();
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
bool pairingFailed()
{
    return failed;
}
const char *advertisedName()
{
    return freeSlot() < 0 ? "" : DEVICE_NAME;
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
bool pairingFailed()
{
    return false;
}
const char *advertisedName()
{
    return "T-Deck Keyboard";
}
void sendKey(uint32_t) {}
} // namespace TDeckBluetoothKeyboard
#endif
