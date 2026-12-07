"""Run: python3 stm32/PROJECT/tests/test_uart.py (requires a host C/C++ compiler)."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / "Core/Src/main.c").read_text()
variables = source.split("/* USER CODE BEGIN PV */")[1].split("/* USER CODE END PV */")[0]
commands = (source[source.index("static void ApplyLight"):source.index("static void InitLedPwm")]
            + source[source.index("static uint8_t ReadPercent"):source.index("static uint8_t UpdateButton")])

stub = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define MODE_AUTO 0
#define MODE_MANUAL 1
#define GPIO_PIN_SET 1
#define GPIO_PIN_RESET 0
#define HAL_OK 0
#define LED_R_GPIO_Port 0
#define LED_R_Pin 4
#define USART6 6
#define USART6_IRQn 6
typedef int GPIO_PinState;
typedef struct { int Instance; } UART_HandleTypeDef;
static UART_HandleTypeDef huart6 = {USART6};
static unsigned receive_count;
static struct { uint32_t CCR1, CCR2, CCR3; } timer;
#define TIM3 (&timer)
static char reply[80];
static int HAL_UART_Receive_IT(UART_HandleTypeDef *u, uint8_t *b, int n) {
  (void)u; (void)b; assert(n == 1); receive_count++; return HAL_OK;
}
static int HAL_UART_Transmit(UART_HandleTypeDef *u, uint8_t *b, uint16_t n, int ms) {
  (void)u; (void)ms; assert(n < sizeof(reply)); memcpy(reply, b, n); reply[n] = 0; return HAL_OK;
}
static void HAL_NVIC_DisableIRQ(int n) { (void)n; }
static void HAL_NVIC_EnableIRQ(int n) { (void)n; }
static void HAL_UART_AbortReceive(UART_HandleTypeDef *u) { (void)u; }
static void Error_Handler(void) { assert(0); }
'''

checks = r'''
static void feed(const char *s) {
  while (*s) { rx_byte = (uint8_t)*s++; HAL_UART_RxCpltCallback(&huart6); }
}
static void expect(const char *command, const char *response) {
  feed(command); assert(ProcessCommand()); assert(strcmp(reply, response) == 0);
}
int main(void) {
  assert(mode == MODE_AUTO);
  expect("POWER 1\n", "ERR MANUAL_REQUIRED\r\n"); assert(TIM3->CCR1 == 0);
  feed("MODE MAN"); assert(!ProcessCommand()); assert(mode == MODE_AUTO);
  expect("UAL\r\n", "OK\r\n"); assert(mode == MODE_MANUAL);
  expect("POWER 1\n", "OK\r\n"); assert(TIM3->CCR1 == 1000 && light_on == 1);
  expect("POWER 0\n", "OK\r\n"); assert(TIM3->CCR1 == 0 && light_on == 0);
  expect("POWER 1 extra\n", "ERR COMMAND\r\n"); assert(TIM3->CCR1 == 0);
  expect("power 1\n", "ERR COMMAND\r\n");
  expect("xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxPOWER 1\n", "ERR LINE\r\n");
  assert(TIM3->CCR1 == 0);
  expect("POWER 1\n", "OK\r\n");
  expect("MODE AUTO\n", "OK\r\n"); assert(mode == MODE_AUTO);
  expect("POWER 0\n", "ERR MANUAL_REQUIRED\r\n"); assert(TIM3->CCR1 == 1000);
  feed("\r\n"); assert(!ProcessCommand());
  feed("MODE MANUAL\nPOWER "); assert(ProcessCommand());
  feed("1\n"); assert(ProcessCommand()); assert(strcmp(reply, "ERR LINE\r\n") == 0);
  expect("POWER 0\n", "OK\r\n"); assert(TIM3->CCR1 == 0);
  feed("MODE AU"); HAL_UART_ErrorCallback(&huart6);
  expect("TO\n", "ERR LINE\r\n"); assert(mode == MODE_MANUAL);
  expect("MODE AUTO\n", "OK\r\n");
  feed("MODE MANUAL\n"); HAL_UART_ErrorCallback(&huart6);
  assert(!ProcessCommand()); assert(mode == MODE_AUTO);
  expect("\n", "ERR LINE\r\n");
  expect("BRIGHTNESS 25\n", "ERR MANUAL_REQUIRED\r\n");
  expect("MODE MANUAL\n", "OK\r\n");
  expect("BRIGHTNESS 25\n", "OK\r\n"); assert(brightness == 25 && light_on && TIM3->CCR1 == 250);
  expect("POWER 0\n", "OK\r\n"); assert(TIM3->CCR1 == 0 && brightness == 25);
  expect("POWER 1\n", "OK\r\n"); assert(TIM3->CCR1 == 250);
  expect("BRIGHTNESS 100\n", "OK\r\n"); assert(TIM3->CCR1 == 1000);
  expect("BRIGHTNESS 0\n", "OK\r\n"); assert(!light_on && TIM3->CCR1 == 0);
  expect("POWER 1\n", "OK\r\n"); assert(brightness == 100 && TIM3->CCR1 == 1000);
  const char *invalid[] = {"BRIGHTNESS ", "BRIGHTNESS -1", "BRIGHTNESS 101", "BRIGHTNESS 1000", "BRIGHTNESS 1x", "BRIGHTNESS 2 extra"};
  for (unsigned i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
    assert(strcmp(ApplyCommand(invalid[i]), "ERR COMMAND\r\n") == 0);
    assert(brightness == 100 && TIM3->CCR1 == 1000);
  }
  expect("BRIGHTNESS 25\n", "OK\r\n");
  expect("MODE AUTO\n", "OK\r\n"); assert(TIM3->CCR1 == 1000);
  expect("MODE MANUAL\n", "OK\r\n"); assert(TIM3->CCR1 == 250);
  expect("COLOR 25 50\n", "OK\r\n");
  assert(red == 25 && green == 50 && TIM3->CCR1 == 62 && TIM3->CCR2 == 125 && TIM3->CCR3 == 62);
  expect("BRIGHTNESS 100\n", "OK\r\n");
  assert(TIM3->CCR1 == 250 && TIM3->CCR2 == 500 && TIM3->CCR3 == 250);
  expect("POWER 0\n", "OK\r\n"); assert(TIM3->CCR1 == 0 && TIM3->CCR2 == 0 && TIM3->CCR3 == 0);
  expect("POWER 1\n", "OK\r\n");
  expect("COLOR 0 0\n", "OK\r\n"); assert(TIM3->CCR1 == 0 && TIM3->CCR2 == 0 && TIM3->CCR3 == 1000);
  expect("COLOR 0 100\n", "OK\r\n"); assert(TIM3->CCR2 == 1000 && TIM3->CCR3 == 0);
  expect("COLOR 100 0\n", "OK\r\n"); assert(TIM3->CCR1 == 1000 && TIM3->CCR2 == 0);
  const char *invalid_colors[] = {"COLOR ", "COLOR 1", "COLOR -1 5", "COLOR 100 1", "COLOR 50 51", "COLOR 101 0", "COLOR 0 1000", "COLOR 1 2 extra", "COLOR 1.5 2", "COLOR 1  2"};
  for (unsigned i = 0; i < sizeof(invalid_colors) / sizeof(invalid_colors[0]); i++) {
    assert(strcmp(ApplyCommand(invalid_colors[i]), "ERR COMMAND\r\n") == 0);
    assert(red == 100 && green == 0 && TIM3->CCR1 == 1000);
  }
  expect("MODE AUTO\n", "OK\r\n");
  expect("COLOR 10 20\n", "OK\r\n");
  assert(mode == MODE_AUTO && light_on && TIM3->CCR1 == 100 && TIM3->CCR2 == 200 && TIM3->CCR3 == 700);
  light_on = 0;
  expect("COLOR 25 25\n", "OK\r\n");
  assert(mode == MODE_AUTO && !light_on && TIM3->CCR1 == 0 && TIM3->CCR2 == 0 && TIM3->CCR3 == 0);
  expect("MODE MANUAL\n", "OK\r\n");
  expect("COLOR 25 50\n", "OK\r\n");
  expect("BRIGHTNESS 40\n", "OK\r\n");
  assert(TIM3->CCR1 == 100 && TIM3->CCR2 == 200 && TIM3->CCR3 == 100);
  expect("MODE AUTO\n", "OK\r\n");
  assert(TIM3->CCR1 == 250 && TIM3->CCR2 == 500 && TIM3->CCR3 == 250);
  expect("MODE MANUAL\n", "OK\r\n"); assert(TIM3->CCR2 == 200);
  expect("POWER 0\n", "OK\r\n");
  expect("COLOR 0 100\n", "OK\r\n");
  assert(!light_on && brightness == 40 && TIM3->CCR1 == 0 && TIM3->CCR2 == 0 && TIM3->CCR3 == 0);
  assert(receive_count > 100);
  puts("UART command tests passed");
}
'''

with tempfile.TemporaryDirectory() as directory:
    path = Path(directory)
    test = path / "test.c"
    test.write_text(stub + variables + commands + checks)
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Wno-unused-variable", str(test), "-o", str(path / "test")], check=True)
    subprocess.run([str(path / "test")], check=True)
