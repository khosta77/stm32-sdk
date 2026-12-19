module;
#include <cstdint>
#include "cmsis/stm32g0xx.h"
export module driver.stm32g0.adc;

import driver.types;
import driver.adc;
import driver.reg;
import driver.stm32g0.clock;

export namespace driver {
namespace stm32g0 {

class Adc {
  ADC_TypeDef &_periph;
  AdcConfig _cfg;
  Status _status{Status::Ok};

public:
  Adc(ADC_TypeDef &periph, const AdcConfig &cfg) : _periph(periph), _cfg(cfg) {
    const Result<uint8_t> resolution = adcResolutionCode(cfg.resolutionBits);
    const Result<uint8_t> sample = g0AdcSampleCode(cfg.sampleCycles);
    if (!resolution.ok()) {
      _status = resolution.status();
      return;
    }
    if (!sample.ok()) {
      _status = sample.status();
      return;
    }
    reg::set(RCC->APBENR2, RCC_APBENR2_ADCEN);
    __DSB();
    reg::set(_periph.CR, ADC_CR_ADVREGEN);
    for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
      if (i + 1U == n) {
        break;
      }
    }
    reg::modify(
        _periph.CFGR1,
        ADC_CFGR1_RES,
        static_cast<uint32_t>(resolution.value()) << ADC_CFGR1_RES_Pos
    );
    reg::clear(_periph.SMPR, ADC_SMPR_SMPSEL);
    reg::modify(
        _periph.SMPR,
        ADC_SMPR_SMP1,
        static_cast<uint32_t>(sample.value()) << ADC_SMPR_SMP1_Pos
    );
    reg::set(_periph.CR, ADC_CR_ADEN);
    bool ready = false;
    for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
      if (reg::read(_periph.ISR, ADC_ISR_ADRDY)) {
        ready = true;
        break;
      }
    }
    if (!ready) {
      _status = Status::Timeout;
    }
  }

  [[nodiscard]] Status status() const { return _status; }
  [[nodiscard]] static uint8_t maxChannel() { return 18U; }

  [[nodiscard]] Result<uint16_t> read(uint8_t channel) {
    if (_status != Status::Ok) {
      return _status;
    }
    if (channel > maxChannel()) {
      return Status::InvalidArg;
    }
    reg::write(_periph.CHSELR, 1U << channel);
    reg::write(_periph.ISR, ADC_ISR_EOC | ADC_ISR_EOS);
    reg::set(_periph.CR, ADC_CR_ADSTART);
    for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
      if (reg::read(_periph.ISR, ADC_ISR_EOC)) {
        return Result<uint16_t>{
            static_cast<uint16_t>(reg::get(_periph.DR) & 0xFFFFU)
        };
      }
    }
    return Result<uint16_t>{Status::Timeout};
  }
};

static_assert(IAdc<Adc>, "Adc must model driver::IAdc");

}  // namespace stm32g0
}  // namespace driver
