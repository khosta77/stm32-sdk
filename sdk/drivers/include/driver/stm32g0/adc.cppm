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

public:
  Adc(ADC_TypeDef &periph, const AdcConfig &cfg) : _periph(periph), _cfg(cfg) {
    reg::set(RCC->APBENR2, RCC_APBENR2_ADCEN);
    __DSB();
    reg::set(_periph.CR, ADC_CR_ADVREGEN);
    reg::set(_periph.CR, ADC_CR_ADEN);
    for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
      if (reg::read(_periph.ISR, ADC_ISR_ADRDY)) {
        break;
      }
    }
  }

  [[nodiscard]] static uint8_t maxChannel() { return 18U; }

  [[nodiscard]] Result<uint16_t> read(uint8_t channel) {
    if (channel > maxChannel()) {
      return Status::InvalidArg;
    }
    reg::write(_periph.CHSELR, 1U << channel);
    reg::modify(_periph.SMPR, ADC_SMPR_SMP1, 0U);
    reg::set(_periph.ISR, ADC_ISR_EOC | ADC_ISR_EOS);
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
