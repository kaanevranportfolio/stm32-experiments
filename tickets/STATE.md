# STATE · stm32-experiments
Checkpoint: #1 · 2026-12-26 09:58
Last commit: stm32-experiments: ce6929a "Add README"

## Direction
STM32F103 generates PWM, STM32F411 samples it and does the DSP. Work continues in this repository.

## Active decisions
- Both boards are fed from the UH400 hub, without its adapter.
- PB6 (PWM out, F103) and PA1 (ADC in, F411) can stay for now.

## Waiting on (who, what)
- User: measure GND to GND before connecting the signal wire.
- User: approval of wiring figure cc6dc6 is not recorded yet.
- F411 values marked [A] need the DS10314 datasheet.

## Watch out
- `platformio.ini` has only the F103 env; there is no F411 env yet.

## Next step
- The coordinator writes the first ticket.
