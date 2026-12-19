module;
#include <cstdint>
#include "cmsis/stm32f4xx.h"
export module driver.stm32f4.adc;

import driver.types;
import driver.adc;
import driver.reg;
import driver.stm32f4.clock;

export namespace driver {
namespace stm32f4 {

class Adc {
  ADC_TypeDef &_periph;
  AdcConfig _cfg;

public:
  Adc(ADC_TypeDef &periph, const AdcConfig &cfg) : _periph(periph), _cfg(cfg) {
    if (&_periph == ADC1 || &_periph == ADC2 || &_periph == ADC3) {
      reg::set(RCC->APB2ENR, RCC_APB2ENR_ADC1EN);
    }
    __DSB();
    reg::clear(_periph.CR1, ADC_CR1_RES);
    const uint32_t res = (_cfg.resolutionBits == 12U)   ? 0U
                         : (_cfg.resolutionBits == 10U) ? 1U
                         : (_cfg.resolutionBits == 8U)  ? 2U
                                                        : 3U;
    reg::modify(_periph.CR1, ADC_CR1_RES, res << ADC_CR1_RES_Pos);
    reg::set(_periph.CR2, ADC_CR2_ADON);
  }

  [[nodiscard]] static uint8_t maxChannel() { return 15U; }

  [[nodiscard]] Result<uint16_t> read(uint8_t channel) {
    if (channel > maxChannel()) {
      return Status::InvalidArg;
    }
    reg::modify(_periph.SQR3, ADC_SQR3_SQ1, channel << ADC_SQR3_SQ1_Pos);
    reg::modify(_periph.SQR1, ADC_SQR1_L, 0U);
    const uint32_t smp =
        channel < 10U ? (uint32_t{_cfg.sampleCycles} & 0x7U) : 0U;
    const uint32_t shift = (channel < 10U ? channel : (channel - 10U)) * 3U;
    if (channel < 10U) {
      reg::modify(_periph.SMPR2, 0x7U << shift, smp << shift);
    } else {
      reg::modify(_periph.SMPR1, 0x7U << shift, smp << shift);
    }
    reg::set(_periph.CR2, ADC_CR2_SWSTART);
    for (uint32_t i = 0, n = getTimeoutLoops(); i < n; ++i) {
      if (reg::read(_periph.SR, ADC_SR_EOC)) {
        return Result<uint16_t>{
            static_cast<uint16_t>(reg::get(_periph.DR) & 0xFFFFU)
        };
      }
    }
    return Result<uint16_t>{Status::Timeout};
  }
};

static_assert(IAdc<Adc>, "Adc must model driver::IAdc");

}  // namespace stm32f4
}  // namespace driver
