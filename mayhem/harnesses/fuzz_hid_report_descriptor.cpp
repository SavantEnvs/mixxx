// Fuzz Mixxx's USB HID report descriptor parser
// (src/controllers/hid/hidreportdescriptor.cpp) — the descriptor and the input
// reports both come from the attached device.
//
// Input layout: [u16 LE descriptor length][descriptor bytes][input report bytes].
// The parsed controls are then decoded from the input report with
// extractLogicalValue(), as ControllerHidReportTabsManager does for every
// report the device sends.
#include <QByteArray>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "controllers/hid/hidreportdescriptor.h"

using namespace hid::reportDescriptor;

namespace {
volatile int64_t g_sink;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size < 2) {
        return -1;
    }
    size_t descLen = data[0] | (static_cast<size_t>(data[1]) << 8);
    data += 2;
    size -= 2;
    if (descLen > size) {
        descLen = size;
    }
    const std::vector<uint8_t> descriptor(data, data + descLen);
    const QByteArray inputReport(reinterpret_cast<const char*>(data + descLen),
            static_cast<qsizetype>(size - descLen));

    HidReportDescriptor parser(descriptor);
    Collection collection = parser.parse();
    g_sink += collection.getReports().size() + parser.isDeviceWithReportIds();

    for (const auto& [collectionIdx, reportType, reportId] : parser.getListOfReports()) {
        auto reportOpt = parser.getReport(reportType, reportId);
        if (!reportOpt) {
            continue;
        }
        const Report& report = reportOpt->get();
        g_sink += collectionIdx + report.getReportSize();
        for (const Control& control : report.getControls()) {
            g_sink += control.m_usage + control.m_bytePosition + control.m_bitSize;
            if (reportType == HidReportType::Input) {
                g_sink += extractLogicalValue(inputReport, control);
            }
        }
    }
    return 0;
}
