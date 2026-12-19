module;
#include <cstdint>
#include "cmsis/stm32g0xx.h"
export module driver.stm32g0.pwm;

import driver.types;
import driver.pwm;
import driver.reg;
import driver.stm32g0.clock;

export namespace driver {
namespace stm32g0 {

class Pwm {
  TIM_TypeDef &_tim;
  uint8_t _channel;
  PwmConfig _cfg{0, 0};
  PwmTiming _timing{0, 0, 0, 0};
  bool _configured{false};

  [[nodiscard]] static volatile uint32_t &ccr(TIM_TypeDef &tim, uint8_t ch) {
    if (ch == 1)
      return tim.CCR1;
    if (ch == 2)
      return tim.CCR2;
    if (ch == 3)
      return tim.CCR3;
    return tim.CCR4;
  }

  void outputEnable() {
    if (_channel == 1) {
      reg::set(_tim.CCER, TIM_CCER_CC1E);
      reg::modify(
          _tim.CCMR1,
          TIM_CCMR1_OC1M,
          TIM_CCMR1_OC1M_1 | TIM_CCMR1_OC1M_2
      );
    } else if (_channel == 2) {
      reg::set(_tim.CCER, TIM_CCER_CC2E);
      reg::modify(
          _tim.CCMR1,
          TIM_CCMR1_OC2M,
          TIM_CCMR1_OC2M_1 | TIM_CCMR1_OC2M_2
      );
    } else if (_channel == 3) {
      reg::set(_tim.CCER, TIM_CCER_CC3E);
      reg::modify(
          _tim.CCMR2,
          TIM_CCMR2_OC3M,
          TIM_CCMR2_OC3M_1 | TIM_CCMR2_OC3M_2
      );
    } else {
      reg::set(_tim.CCER, TIM_CCER_CC4E);
      reg::modify(
          _tim.CCMR2,
          TIM_CCMR2_OC4M,
          TIM_CCMR2_OC4M_1 | TIM_CCMR2_OC4M_2
      );
    }
  }

public:
  Pwm(TIM_TypeDef &tim, uint8_t channel, const PwmConfig &cfg)
      : _tim(tim), _channel(channel) {
    (void) configure(cfg);
  }

  [[nodiscard]] Status configure(const PwmConfig &cfg) {
    if (_channel < 1 || _channel > 4) {
      return Status::InvalidArg;
    }
    const Result<PwmTiming> timing = computePwmTiming(getTimerClock(_tim), cfg);
    if (!timing.ok()) {
      return timing.status();
    }
    _cfg = cfg;
    _timing = timing.value();
    _configured = true;
    reg::clear(_tim.CR1, TIM_CR1_CEN);
    reg::write(_tim.PSC, _timing.psc);
    reg::write(_tim.ARR, _timing.arr);
    outputEnable();
    return setDuty(cfg.dutyPercent);
  }

  [[nodiscard]] Status setDuty(uint8_t duty) {
    if (!_configured || duty > 100) {
      return Status::InvalidArg;
    }
    const Result<uint32_t> ccrValue = pwmDutyCcr(_timing.arr, duty);
    if (!ccrValue.ok()) {
      return ccrValue.status();
    }
    reg::write(ccr(_tim, _channel), ccrValue.value());
    return Status::Ok;
  }

  [[nodiscard]] Status start() {
    if (!_configured) {
      return Status::InvalidArg;
    }
    reg::set(_tim.CR1, TIM_CR1_CEN);
    return Status::Ok;
  }

  void stop() { reg::clear(_tim.CR1, TIM_CR1_CEN); }
};

static_assert(IPwm<Pwm>, "Pwm must model driver::IPwm");

}  // namespace stm32g0
}  // namespace driver
