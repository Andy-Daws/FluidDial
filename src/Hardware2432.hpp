
#ifdef S3_PENDANT
// The USB port is separate: UART1 on the pendant carrier's J4
constexpr static const int PND_RX_FNC_TX_PIN = GPIO_NUM_18;
constexpr static const int PND_TX_FNC_RX_PIN = GPIO_NUM_17;
constexpr static const int FNC_UART_NUM      = 1;
#else
// This variant lets you control the backlight via GPIO 21,
// and opens up GPIO pins that could be used for other
// purposes, but you do not have debug output.

constexpr static const int PND_RX_FNC_TX_PIN = GPIO_NUM_1;
constexpr static const int PND_TX_FNC_RX_PIN = GPIO_NUM_3;
constexpr static const int FNC_UART_NUM      = 0;
#endif

// GPIO assignments for the encoder are set by
// init_hardware() in Hardware2432.cpp, based
// on which board variant is in use.
