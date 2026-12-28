// Matter's electrical measurements for plugin firmware: esp-matter has no storage for them, so
// whoever measures serves them itself.
#pragma once

#include "espm.h"

#include <cmath>
#include <esp_log.h>
#include <app/AttributeAccessInterface.h>
#include <app/AttributeAccessInterfaceRegistry.h>
#include <app/EventLogging.h>
#include <app/reporting/reporting.h>

/** Equal, or both unknown (NAN). */
inline bool espm_same(double a, double b) { return a == b || (std::isnan(a) && std::isnan(b)); }

/** Matter counts in thousandths (mW, mV, mA, mHz); NAN: null. */
inline CHIP_ERROR espm_encode_milli(chip::app::AttributeValueEncoder &encoder, double v)
{
    if (std::isnan(v)) return encoder.EncodeNull();
    return encoder.Encode((int64_t)std::llround(v * 1000));
}

/** Fill a cluster's MeasurementAccuracyStruct; `percent` in 0.01 %. `range` must outlive it. */
template <typename Accuracy, typename Range, typename Type>
void espm_accuracy(Accuracy &a, Range &range, Type type, int64_t min, int64_t max, uint16_t percent)
{
    range.rangeMin = min;
    range.rangeMax = max;
    range.percentMax.SetValue(percent);
    a.measurementType = type;
    a.measured = true;
    a.minMeasuredValue = min;
    a.maxMeasuredValue = max;
    a.accuracyRanges = {&range, 1};
}

/** The Electrical Energy Measurement cluster of an endpoint: cumulative energy. */
class EspmEnergyAttrs : public chip::app::AttributeAccessInterface {
public:
    /** `percent`: accuracy in 0.01 %. */
    EspmEnergyAttrs(chip::EndpointId ep, uint16_t percent)
        : AttributeAccessInterface(chip::MakeOptional(ep), chip::app::Clusters::ElectricalEnergyMeasurement::Id),
          m_endpoint(ep), m_percent(percent)
    {
    }

    /**
     * New values in Wh (NAN: unknown), measured at `at` (µs since boot): reports what changed, and new
     * measurements every 15 minutes as an event. Matter stack lock held (espm_locked).
     */
    void set(double imported, double exported, int64_t at)
    {
        namespace E = chip::app::Clusters::ElectricalEnergyMeasurement;
        namespace A = E::Attributes;
        const bool measured = at != m_at;
        const bool in = !espm_same(m_imported, imported), out = !espm_same(m_exported, exported);
        m_imported = imported;
        m_exported = exported;
        m_at = at;
        if (in) MatterReportingAttributeChangeCallback(m_endpoint, E::Id, A::CumulativeEnergyImported::Id);
        if (out) MatterReportingAttributeChangeCallback(m_endpoint, E::Id, A::CumulativeEnergyExported::Id);

        if (!measured || at - m_event_at < EVENT_US || (std::isnan(imported) && std::isnan(exported))) return;
        m_event_at = at;
        E::Events::CumulativeEnergyMeasured::Type event;
        if (!std::isnan(imported)) event.energyImported.SetValue(energy(imported));
        if (!std::isnan(exported)) event.energyExported.SetValue(energy(exported));
        chip::EventNumber number;
        if (chip::app::LogEvent(event, m_endpoint, number) != CHIP_NO_ERROR)
            ESP_LOGW("espm_energy", "Energy event not logged");
    }

    CHIP_ERROR Read(const chip::app::ConcreteReadAttributePath &path, chip::app::AttributeValueEncoder &encoder) override
    {
        namespace E = chip::app::Clusters::ElectricalEnergyMeasurement;
        switch (path.mAttributeId) {
        case E::Attributes::Accuracy::Id: {
            E::Structs::MeasurementAccuracyRangeStruct::Type range;
            E::Structs::MeasurementAccuracyStruct::Type a;
            espm_accuracy(a, range, E::MeasurementTypeEnum::kElectricalEnergy, 0, 1000000000000000LL, m_percent); // 1 TWh
            return encoder.Encode(a);
        }
        case E::Attributes::CumulativeEnergyImported::Id: return encode(encoder, m_imported);
        case E::Attributes::CumulativeEnergyExported::Id: return encode(encoder, m_exported);
        default: return CHIP_NO_ERROR; // revision and features: esp-matter's
        }
    }

private:
    static constexpr int64_t EVENT_US = 900 * 1000000LL;

    using Energy = chip::app::Clusters::ElectricalEnergyMeasurement::Structs::EnergyMeasurementStruct::Type;

    /** … up to the last measurement, in mWh. */
    Energy energy(double wh) const
    {
        Energy e;
        e.energy = std::llround(wh * 1000);
        e.endSystime.SetValue(m_at / 1000);
        return e;
    }
    CHIP_ERROR encode(chip::app::AttributeValueEncoder &encoder, double wh) const
    {
        if (std::isnan(wh)) return encoder.EncodeNull();
        return encoder.Encode(energy(wh));
    }

    chip::EndpointId m_endpoint;
    uint16_t m_percent;
    double m_imported = NAN, m_exported = NAN;
    int64_t m_at = 0, m_event_at = 0;
};
