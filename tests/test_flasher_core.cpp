#include "model/CatalogJson.h"
#include "model/EsptoolRunner.h"
#include "model/FirmwareModel.h"
#include "model/I18n.h"
#include "model/SerialPortModel.h"

#include <cassert>
#include <iostream>

using namespace zeroflasher;

int main() {
    // I18n toggle
    I18n::SetLanguage(Language::EN);
    assert(std::string(I18n::Tr(StrKey::AppTitle)) == "Zero Flasher");
    I18n::ToggleLanguage();
    assert(std::string(I18n::Tr(StrKey::AppTitle)) == "Zero 刷机");

    // Serial port filter
    assert(SerialPortModel::IsEspSerialPortName("ttyACM0"));
    assert(SerialPortModel::IsEspSerialPortName("ttyUSB0"));
    assert(!SerialPortModel::IsEspSerialPortName("ttyS0"));
    assert(!SerialPortModel::IsEspSerialPortName("tty0"));

    // Chip compatibility safety check
    assert(FirmwareModel::IsChipCompatible("ESP32-S3", "ESP32-S3 (revision v0.2)"));
    assert(!FirmwareModel::IsChipCompatible("ESP32-S3", "ESP32-D0WDQ6"));
    assert(FirmwareModel::IsChipCompatible("", "ESP32-S3")); // local generic .bin
    assert(FirmwareModel::FormatSize(1536 * 1024) == "1.50 MB");

    // esptool progress & chip parsing
    assert(EsptoolRunner::ParseProgressPercent("Writing at 0x00020000... (42 %)") == 42);
    assert(EsptoolRunner::ParseProgressPercent("Writing at 0x00100000... (100%)") == 100);
    assert(EsptoolRunner::ParseProgressPercent("Connecting...") == -1);

    const std::string chipOut =
        "Detecting chip type... ESP32-S3\n"
        "Chip is ESP32-S3 (QFN56) (revision v0.2)\n";
    assert(EsptoolRunner::ParseChipName(chipOut) == "ESP32-S3");

    auto writeArgs = EsptoolRunner::BuildWriteFlashArgs("/dev/ttyACM0", "/home/hebian/firmwares/adv.bin", "0x0", 460800, "esptool", false);
    assert(writeArgs.size() == 9);
    assert(writeArgs.back() == "/home/hebian/firmwares/adv.bin");

    auto noStubWriteArgs = EsptoolRunner::BuildWriteFlashArgs("/dev/ttyACM0", "/home/hebian/firmwares/adv.bin", "0x0", 460800, "esptool", true);
    assert(noStubWriteArgs[1] == "--no-stub");
    assert(noStubWriteArgs.size() == 9); // --no-stub added, -z omitted

    auto noStubEraseArgs = EsptoolRunner::BuildEraseFlashArgs("/dev/ttyACM0", "esptool", true);
    assert(noStubEraseArgs[1] == "--no-stub");

    const std::string sampleCatalog = R"({
      "schema": 1,
      "firmwares": [
        {
          "id": "adv-demo",
          "name": "Cardputer-Adv Demo",
          "device": "Cardputer-Adv",
          "chip": "ESP32-S3",
          "version": "1.0.0",
          "offset": "0x0",
          "baud": 460800,
          "url": "https://example.com/adv.bin"
        }
      ]
    })";
    auto catalog = CatalogJson::Parse(sampleCatalog);
    assert(catalog.size() == 1);
    assert(catalog[0].id == "adv-demo");
    assert(catalog[0].chip == "ESP32-S3");
    assert(catalog[0].baud == 460800);

    std::cout << "All Zero Flasher core tests passed!" << std::endl;
    return 0;
}
