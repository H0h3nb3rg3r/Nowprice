#include "BleMesh.h"
#include <NimBLEDevice.h>
#include "config.h"

BleMesh Mesh;

static const uint8_t MESH_MAGIC = 0xA5;

// UUIDs do serviço de provisionamento
static const char *PROVISION_SERVICE_UUID = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
static const char *PROVISION_CHAR_UUID    = "6e400002-b5a3-f393-e0a9-e50e24dcca9e";

static NimBLEScan        *g_scan        = nullptr;
static NimBLEAdvertising *g_advertising = nullptr;
static NimBLEServer      *g_server      = nullptr;

static portMUX_TYPE g_meshMux = portMUX_INITIALIZER_UNLOCKED;

// ------------------------------------------------------------
// Checksum simples (XOR)
// ------------------------------------------------------------
uint8_t BleMesh::checksum(const MeshPacket &p) {
    const uint8_t *b = reinterpret_cast<const uint8_t *>(&p);
    uint8_t x = 0;
    for (size_t i = 0; i < sizeof(MeshPacket) - 1; i++) x ^= b[i];
    return x;
}

// ------------------------------------------------------------
// Callbacks de scan: rodam na tarefa do NimBLE (Core 0)
// Apenas validam e enfileiram para processamento seguro no Core 1
// ------------------------------------------------------------
class MeshScanCallbacks : public NimBLEAdvertisedDeviceCallbacks {
public:
    void onResult(NimBLEAdvertisedDevice *dev) override {
        if (!dev->haveManufacturerData()) return;

        std::string mfg = dev->getManufacturerData();
        if (mfg.size() != 2 + sizeof(MeshPacket)) return;

        uint16_t companyId = (uint8_t)mfg[0] | ((uint8_t)mfg[1] << 8);
        if (companyId != BLE_MANUFACTURER_ID) return;

        MeshPacket pkt;
        memcpy(&pkt, mfg.data() + 2, sizeof(MeshPacket));

        if (pkt.magic != MESH_MAGIC) return;
        if (BleMesh::checksum(pkt) != pkt.checksum) return;

        Mesh.enqueueIncomingPacket(pkt);
    }
};
static MeshScanCallbacks g_scanCallbacks;

// ------------------------------------------------------------
// Callback da característica GATT de provisionamento (Core 0)
// ------------------------------------------------------------
class MeshProvisionCharCallbacks : public NimBLECharacteristicCallbacks {
public:
    void onWrite(NimBLECharacteristic *chr) override {
        std::string v = chr->getValue();
        if (v.empty()) return;
        Mesh.enqueueProvision(v.c_str());
    }
};
static MeshProvisionCharCallbacks g_provisionCallbacks;

// ------------------------------------------------------------
// Enfileiramento thread-safe (Core 0 -> Core 1)
// ------------------------------------------------------------
void BleMesh::enqueueIncomingPacket(const MeshPacket &pkt) {
    portENTER_CRITICAL(&g_meshMux);
    uint8_t nextHead = (_rxHead + 1) % RX_QUEUE_SIZE;
    if (nextHead != _rxTail) {
        _rxQueue[_rxHead] = pkt;
        _rxHead = nextHead;
    }
    portEXIT_CRITICAL(&g_meshMux);
}

void BleMesh::enqueueProvision(const char *json) {
    portENTER_CRITICAL(&g_meshMux);
    strlcpy(_pendingProvisionJson, json, sizeof(_pendingProvisionJson));
    _hasPendingProvision = true;
    portEXIT_CRITICAL(&g_meshMux);
}

// ------------------------------------------------------------
// begin()
// ------------------------------------------------------------
void BleMesh::begin(uint16_t tagId) {
    _tagId = tagId;

    String devName = String(DEVICE_NAME_PREFIX) + "-" + String(_tagId);
    NimBLEDevice::init(devName.c_str());
    NimBLEDevice::setPower(ESP_PWR_LVL_P6);

    // Servidor GATT (usado durante o modo de provisionamento)
    g_server = NimBLEDevice::createServer();
    NimBLEService *service = g_server->createService(PROVISION_SERVICE_UUID);
    NimBLECharacteristic *provChar = service->createCharacteristic(
        PROVISION_CHAR_UUID,
        NIMBLE_PROPERTY::WRITE
    );
    provChar->setCallbacks(&g_provisionCallbacks);
    service->start();

    g_advertising = NimBLEDevice::getAdvertising();

    g_scan = NimBLEDevice::getScan();
    g_scan->setAdvertisedDeviceCallbacks(&g_scanCallbacks, false);
    g_scan->setActiveScan(true);
    g_scan->setInterval((BLE_MESH_SCAN_INTERVAL_MS * 1000) / 625);
    g_scan->setWindow((BLE_MESH_SCAN_WINDOW_MS * 1000) / 625);

    memset(_seenIds, 0, sizeof(_seenIds));
    randomSeed(esp_random());

    startScanning();
}

void BleMesh::startScanning() {
    if (g_scan && !g_scan->isScanning()) {
        g_scan->start(0, nullptr, false);
    }
}

void BleMesh::stopAdvertising() {
    if (g_advertising && g_advertising->isAdvertising()) {
        g_advertising->stop();
    }
}

// ------------------------------------------------------------
// Monta o payload de manufacturer data e começa a anunciar
// ------------------------------------------------------------
void BleMesh::startAdvertisingPacket(const MeshPacket &pkt, uint32_t durationMs) {
    if (g_scan && g_scan->isScanning()) g_scan->stop();
    stopAdvertising();
    g_advertising->reset();

    std::string mfg;
    mfg += (char)(BLE_MANUFACTURER_ID & 0xFF);
    mfg += (char)((BLE_MANUFACTURER_ID >> 8) & 0xFF);
    mfg.append(reinterpret_cast<const char *>(&pkt), sizeof(MeshPacket));

    NimBLEAdvertisementData advData;
    advData.setFlags(0x06); // LE General Discoverable, BR/EDR não suportado
    advData.setManufacturerData(mfg);

    NimBLEAdvertisementData emptyScanResp;
    g_advertising->setScanResponse(false);
    g_advertising->setAdvertisementData(advData);
    g_advertising->setScanResponseData(emptyScanResp);
    g_advertising->start();

    _repeating = true;
    _repeatPacket = pkt;
    _repeatStartedAt = millis();
    (void)durationMs;
}

// ------------------------------------------------------------
// Processa um pacote recém-recebido (no Core 1)
// ------------------------------------------------------------
void BleMesh::handleIncomingPacket(const MeshPacket &pkt) {
    if (wasSeen(pkt.msgId)) return;
    markSeen(pkt.msgId);

    if (pkt.type == MESH_MSG_PRICE_UPDATE) {
        bool promo = pkt.flags & 0x01;
        if (_priceCb) _priceCb(pkt.productId, pkt.priceCents, promo);
    }

    if (pkt.ttl > 0) {
        MeshPacket repeat = pkt;
        repeat.ttl -= 1;
        repeat.checksum = checksum(repeat);
        startAdvertisingPacket(repeat, BLE_MESH_ADV_DURATION_MS);
    }
}

// ------------------------------------------------------------
// dedup cache (buffer circular simples)
// ------------------------------------------------------------
bool BleMesh::wasSeen(uint32_t msgId) {
    for (uint8_t i = 0; i < _seenCount; i++) {
        if (_seenIds[i] == msgId) return true;
    }
    return false;
}

void BleMesh::markSeen(uint32_t msgId) {
    _seenIds[_seenHead] = msgId;
    _seenHead = (_seenHead + 1) % BLE_MESH_DEDUP_CACHE;
    if (_seenCount < BLE_MESH_DEDUP_CACHE) _seenCount++;
}

// ------------------------------------------------------------
// Origina uma atualização de preço (chamado por um gateway/admin)
// ------------------------------------------------------------
void BleMesh::broadcastPriceUpdate(uint16_t productId, uint32_t priceCents, bool promo) {
    MeshPacket pkt{};
    pkt.magic      = MESH_MAGIC;
    pkt.msgId      = (uint32_t)esp_random();
    pkt.ttl        = BLE_MESH_MAX_TTL;
    pkt.type       = MESH_MSG_PRICE_UPDATE;
    pkt.productId  = productId;
    pkt.priceCents = priceCents;
    pkt.flags      = promo ? 0x01 : 0x00;
    pkt.checksum   = checksum(pkt);

    markSeen(pkt.msgId);
    startAdvertisingPacket(pkt, BLE_MESH_ADV_DURATION_MS);
}

// ------------------------------------------------------------
// loop(): máquina de estados não bloqueante (Core 1)
// ------------------------------------------------------------
void BleMesh::loop() {
    // 1. Drena fila de pacotes BLE recebidos pelo callback
    while (true) {
        MeshPacket pkt;
        bool hasPkt = false;

        portENTER_CRITICAL(&g_meshMux);
        if (_rxTail != _rxHead) {
            pkt = _rxQueue[_rxTail];
            _rxTail = (_rxTail + 1) % RX_QUEUE_SIZE;
            hasPkt = true;
        }
        portEXIT_CRITICAL(&g_meshMux);

        if (!hasPkt) break;
        if (!_provisioning) {
            handleIncomingPacket(pkt);
        }
    }

    // 2. Processa provisionamento recebido via GATT
    if (_hasPendingProvision) {
        char jsonCopy[384];
        portENTER_CRITICAL(&g_meshMux);
        strlcpy(jsonCopy, _pendingProvisionJson, sizeof(jsonCopy));
        _hasPendingProvision = false;
        portEXIT_CRITICAL(&g_meshMux);

        if (_provisionCb) {
            _provisionCb(String(jsonCopy));
        }
    }

    // 3. Finaliza janela de repetição e volta a escanear
    if (_repeating && (millis() - _repeatStartedAt >= BLE_MESH_ADV_DURATION_MS)) {
        stopAdvertising();
        _repeating = false;
        if (!_provisioning) {
            startScanning();
        }
    }

    // 4. Finaliza janela de provisionamento e volta à mesh normal
    if (_provisioning && (int32_t)(millis() - _provisioningUntil) >= 0) {
        _provisioning = false;
        stopAdvertising();
        g_advertising->reset();
        startScanning();
    }
}

// ------------------------------------------------------------
// Modo de provisionamento: fica conectável por um tempo para que
// um app/gateway grave o produto desta placa via GATT.
// ------------------------------------------------------------
void BleMesh::enterProvisioningMode(uint32_t durationMs) {
    if (g_scan && g_scan->isScanning()) g_scan->stop();
    stopAdvertising();
    _repeating = false;

    g_advertising->reset();
    g_advertising->addServiceUUID(PROVISION_SERVICE_UUID);
    g_advertising->setScanResponse(true);
    g_advertising->start();

    _provisioning = true;
    _provisioningUntil = millis() + durationMs;
}
