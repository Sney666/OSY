// **************************************************************************
//
//                  FreeRTOS lab tasks (1 - 4) in one file
//
// **************************************************************************

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

#include <stdio.h>
#include <cstdint>
#include <algorithm>
#include "board.h"
#include "peripherals.h"
#include "pin_mux.h"
#include "clock_config.h"
#include "fsl_debug_console.h"
#include "mcxn-kit.h"

// ==========================================================================
// PREPINAC AKTIVNI ULOHY: zmen na 1, 2, 3 nebo 4
// ==========================================================================
#define AKTIVNI_ULOHA               4

// **************************************************************************
//! System initialization. Do not modify it!!!
void _mcu_initialization() __attribute__(( constructor( 0x100 ) ));

void _mcu_initialization()
{
    BOARD_InitBootPins();
    BOARD_InitBootClocks();
    BOARD_InitBootPeripherals();
    BOARD_InitDebugConsole();
    CLOCK_EnableClock( kCLOCK_Gpio0 );
    CLOCK_EnableClock( kCLOCK_Gpio1 );
    CLOCK_EnableClock( kCLOCK_Gpio2 );
    CLOCK_EnableClock( kCLOCK_Gpio3 );
    CLOCK_EnableClock( kCLOCK_Gpio4 );
}

// **************************************************************************
//! Global Hardware Objects

#define KIT_LED_NUM                 2
#define RED_LED_NUM                 8

DigitalIn g_but_P3_18( P3_18 );
DigitalIn g_but_P3_19( P3_19 );
DigitalIn g_but_P3_20( P3_20 );
DigitalIn g_but_P3_21( P3_21 );

DigitalOut g_kit_led[ KIT_LED_NUM ] =
{
    P3_16,
    P3_17,
};

DigitalOut g_red_led[ RED_LED_NUM ] =
{
    P4_00,
    P4_01,
    P4_02,
    P4_03,
    P4_12,
    P4_13,
    P4_16,
    P4_20,
};

// Task priorities
#define LOW_TASK_PRIORITY           ( configMAX_PRIORITIES - 4 )
#define NORMAL_TASK_PRIORITY        ( configMAX_PRIORITIES - 3 )
#define HIGH_TASK_PRIORITY          ( configMAX_PRIORITIES - 1 )

// Pomocna funkce pro Delta-Sigma (Bresenham) PWM bez blikani (duty 0..100)
static inline uint8_t dsm_pwm_step( int duty, int &acc )
{
    if ( duty <= 0 ) {
        acc = 0;
        return 0;
    }
    if ( duty >= 100 ) {
        acc = 0;
        return 1;
    }
    acc += duty;
    if ( acc >= 100 ) {
        acc -= 100;
        return 1;
    }
    return 0;
}

// ==========================================================================
// ULOHA 1: SVETELNY HAD (3 LED ze 8)
// Tlacitka: P3_20 (zleva doprava), P3_21 (zprava doleva), dlouhy stisk = STOP
// ==========================================================================
#if AKTIVNI_ULOHA == 1

enum SnakeCmd {
    SNAKE_CMD_NONE = 0,
    SNAKE_CMD_DIR_RIGHT,
    SNAKE_CMD_DIR_LEFT,
    SNAKE_CMD_STOP
};

static QueueHandle_t g_snake_q = nullptr;

static void task_snake_buttons( void *pv )
{
    (void)pv;
    const TickType_t long_press_ticks = pdMS_TO_TICKS( 700 );

    bool prev_l = false, prev_r = false;
    TickType_t start_l = 0, start_r = 0;
    bool long_fired_l = false, long_fired_r = false;

    while ( 1 )
    {
        bool down_l = ( g_but_P3_20.read() == 0 );
        bool down_r = ( g_but_P3_21.read() == 0 );
        TickType_t now = xTaskGetTickCount();

        if ( down_l && !prev_l ) {
            start_l = now;
            long_fired_l = false;
        } else if ( down_l && !long_fired_l && ( now - start_l ) >= long_press_ticks ) {
            long_fired_l = true;
            SnakeCmd c = SNAKE_CMD_STOP;
            xQueueSend( g_snake_q, &c, 0 );
        } else if ( !down_l && prev_l && !long_fired_l ) {
            SnakeCmd c = SNAKE_CMD_DIR_RIGHT;
            xQueueSend( g_snake_q, &c, 0 );
        }

        if ( down_r && !prev_r ) {
            start_r = now;
            long_fired_r = false;
        } else if ( down_r && !long_fired_r && ( now - start_r ) >= long_press_ticks ) {
            long_fired_r = true;
            SnakeCmd c = SNAKE_CMD_STOP;
            xQueueSend( g_snake_q, &c, 0 );
        } else if ( !down_r && prev_r && !long_fired_r ) {
            SnakeCmd c = SNAKE_CMD_DIR_LEFT;
            xQueueSend( g_snake_q, &c, 0 );
        }

        prev_l = down_l;
        prev_r = down_r;
        vTaskDelay( pdMS_TO_TICKS( 20 ) );
    }
}

static void task_snake_move( void *pv )
{
    (void)pv;
    bool running = false;
    int dir = +1; // +1 = doprava, -1 = doleva
    int pos = 0;  // levy okraj hada (0..5), sviti LED [pos, pos+1, pos+2]

    auto clear_all = [&]() {
        for ( int i = 0; i < RED_LED_NUM; i++ ) {
            g_red_led[i].write( 0 );
        }
    };

    auto draw_snake = [&]() {
        clear_all();
        for ( int k = 0; k < 3; k++ ) {
            g_red_led[pos + k].write( 1 );
        }
    };

    clear_all();

    while ( 1 )
    {
        SnakeCmd cmd = SNAKE_CMD_NONE;
        TickType_t wait_ticks = running ? pdMS_TO_TICKS( 180 ) : portMAX_DELAY;

        if ( xQueueReceive( g_snake_q, &cmd, wait_ticks ) == pdTRUE )
        {
            if ( cmd == SNAKE_CMD_STOP ) {
                running = false;
                clear_all();
            } else if ( cmd == SNAKE_CMD_DIR_RIGHT ) {
                if ( !running ) {
                    running = true;
                    dir = +1;
                    pos = 0; // start z leveho okraje doprava (LED 0, 1, 2)
                    draw_snake();
                } else {
                    dir = +1;
                }
            } else if ( cmd == SNAKE_CMD_DIR_LEFT ) {
                if ( !running ) {
                    running = true;
                    dir = -1;
                    pos = RED_LED_NUM - 3; // start z praveho okraje doleva (LED 5, 6, 7)
                    draw_snake();
                } else {
                    dir = -1;
                }
            }
        }
        else if ( running )
        {
            if ( dir > 0 ) {
                if ( pos >= RED_LED_NUM - 3 ) {
                    dir = -1;
                    pos = RED_LED_NUM - 4;
                } else {
                    pos++;
                }
            } else {
                if ( pos <= 0 ) {
                    dir = +1;
                    pos = 1;
                } else {
                    pos--;
                }
            }
            draw_snake();
        }
    }
}

#endif // AKTIVNI_ULOHA == 1

// ==========================================================================
// ULOHA 2: SVETELNY HAD S PWM (hlava 100 %, stred 50 %, ocas 10 %)
// Tlacitka: P3_20 (zleva doprava), P3_21 (zprava doleva), dlouhy stisk = STOP
// ==========================================================================
#if AKTIVNI_ULOHA == 2

enum SnakePwmCmd {
    SNAKE_PWM_NONE = 0,
    SNAKE_PWM_DIR_RIGHT,
    SNAKE_PWM_DIR_LEFT,
    SNAKE_PWM_STOP
};

static QueueHandle_t g_snake_pwm_q = nullptr;
static volatile uint8_t g_snake_pwm_duty[ RED_LED_NUM ] = { 0 };

static void task_snake_pwm_buttons( void *pv )
{
    (void)pv;
    const TickType_t long_press_ticks = pdMS_TO_TICKS( 700 );

    bool prev_l = false, prev_r = false;
    TickType_t start_l = 0, start_r = 0;
    bool long_fired_l = false, long_fired_r = false;

    while ( 1 )
    {
        bool down_l = ( g_but_P3_20.read() == 0 );
        bool down_r = ( g_but_P3_21.read() == 0 );
        TickType_t now = xTaskGetTickCount();

        if ( down_l && !prev_l ) {
            start_l = now;
            long_fired_l = false;
        } else if ( down_l && !long_fired_l && ( now - start_l ) >= long_press_ticks ) {
            long_fired_l = true;
            SnakePwmCmd c = SNAKE_PWM_STOP;
            xQueueSend( g_snake_pwm_q, &c, 0 );
        } else if ( !down_l && prev_l && !long_fired_l ) {
            SnakePwmCmd c = SNAKE_PWM_DIR_RIGHT;
            xQueueSend( g_snake_pwm_q, &c, 0 );
        }

        if ( down_r && !prev_r ) {
            start_r = now;
            long_fired_r = false;
        } else if ( down_r && !long_fired_r && ( now - start_r ) >= long_press_ticks ) {
            long_fired_r = true;
            SnakePwmCmd c = SNAKE_PWM_STOP;
            xQueueSend( g_snake_pwm_q, &c, 0 );
        } else if ( !down_r && prev_r && !long_fired_r ) {
            SnakePwmCmd c = SNAKE_PWM_DIR_LEFT;
            xQueueSend( g_snake_pwm_q, &c, 0 );
        }

        prev_l = down_l;
        prev_r = down_r;
        vTaskDelay( pdMS_TO_TICKS( 20 ) );
    }
}

static void task_snake_pwm_move( void *pv )
{
    (void)pv;
    bool running = false;
    int dir = +1; // +1 = doprava, -1 = doleva
    int pos = 0;  // levy okraj hada (0..5)

    auto clear_duty = [&]() {
        for ( int i = 0; i < RED_LED_NUM; i++ ) {
            g_snake_pwm_duty[i] = 0;
        }
    };

    auto draw_snake_pwm = [&]() {
        clear_duty();
        if ( dir > 0 ) {
            // pohyb doprava: ocas vlevo (10 %), stred (50 %), hlava vpravo (100 %)
            g_snake_pwm_duty[pos]     = 10;
            g_snake_pwm_duty[pos + 1] = 50;
            g_snake_pwm_duty[pos + 2] = 100;
        } else {
            // pohyb doleva: hlava vlevo (100 %), stred (50 %), ocas vpravo (10 %)
            g_snake_pwm_duty[pos]     = 100;
            g_snake_pwm_duty[pos + 1] = 50;
            g_snake_pwm_duty[pos + 2] = 10;
        }
    };

    clear_duty();

    while ( 1 )
    {
        SnakePwmCmd cmd = SNAKE_PWM_NONE;
        TickType_t wait_ticks = running ? pdMS_TO_TICKS( 180 ) : portMAX_DELAY;

        if ( xQueueReceive( g_snake_pwm_q, &cmd, wait_ticks ) == pdTRUE )
        {
            if ( cmd == SNAKE_PWM_STOP ) {
                running = false;
                clear_duty();
            } else if ( cmd == SNAKE_PWM_DIR_RIGHT ) {
                if ( !running ) {
                    running = true;
                    dir = +1;
                    pos = 0;
                } else {
                    dir = +1;
                }
                draw_snake_pwm();
            } else if ( cmd == SNAKE_PWM_DIR_LEFT ) {
                if ( !running ) {
                    running = true;
                    dir = -1;
                    pos = RED_LED_NUM - 3;
                } else {
                    dir = -1;
                }
                draw_snake_pwm();
            }
        }
        else if ( running )
        {
            if ( dir > 0 ) {
                if ( pos >= RED_LED_NUM - 3 ) {
                    dir = -1;
                    pos = RED_LED_NUM - 4;
                } else {
                    pos++;
                }
            } else {
                if ( pos <= 0 ) {
                    dir = +1;
                    pos = 1;
                } else {
                    pos--;
                }
            }
            draw_snake_pwm();
        }
    }
}

static void task_snake_pwm_led( void *pv )
{
    (void)pv;
    int acc[ RED_LED_NUM ] = { 0 };

    while ( 1 )
    {
        for ( int i = 0; i < RED_LED_NUM; i++ )
        {
            g_red_led[i].write( dsm_pwm_step( g_snake_pwm_duty[i], acc[i] ) );
        }
        vTaskDelay( 1 );
    }
}

#endif // AKTIVNI_ULOHA == 2

// ==========================================================================
// ULOHA 3: OVLADANI RGB LED (RGB1: P0_24, P0_25, P0_26)
// Tlacitka: P3_18 (rezim + dlouhy stisk reset), P3_19 (R), P3_20 (G), P3_21 (B)
// ==========================================================================
#if AKTIVNI_ULOHA == 3

static DigitalOut g_rgb_r( P0_24 );
static DigitalOut g_rgb_g( P0_25 );
static DigitalOut g_rgb_b( P0_26 );

struct RgbState {
    int r = 0;
    int g = 0;
    int b = 0;
    int dir = +1; // +1 = zvysovani (vychozi), -1 = snizovani
};

static RgbState g_rgb;
static SemaphoreHandle_t g_rgb_mtx = nullptr;

static int clamp_0_100( int val )
{
    if ( val < 0 ) return 0;
    if ( val > 100 ) return 100;
    return val;
}

static void task_rgb_buttons( void *pv )
{
    (void)pv;
    const TickType_t long_ticks = pdMS_TO_TICKS( 700 );
    bool prev_mode = false;
    TickType_t start_mode = 0;
    bool long_mode_done = false;

    while ( 1 )
    {
        bool d_mode = ( g_but_P3_18.read() == 0 );
        bool d_r    = ( g_but_P3_19.read() == 0 );
        bool d_g    = ( g_but_P3_20.read() == 0 );
        bool d_b    = ( g_but_P3_21.read() == 0 );
        TickType_t now = xTaskGetTickCount();

        if ( xSemaphoreTake( g_rgb_mtx, portMAX_DELAY ) == pdTRUE )
        {
            if ( d_mode && !prev_mode ) {
                start_mode = now;
                long_mode_done = false;
            } else if ( d_mode && !long_mode_done && ( now - start_mode ) >= long_ticks ) {
                long_mode_done = true;
                g_rgb.r = 0;
                g_rgb.g = 0;
                g_rgb.b = 0;
                g_rgb.dir = +1;
            } else if ( !d_mode && prev_mode && !long_mode_done ) {
                g_rgb.dir = ( g_rgb.dir > 0 ) ? -1 : +1;
            }

            if ( d_r ) g_rgb.r = clamp_0_100( g_rgb.r + g_rgb.dir );
            if ( d_g ) g_rgb.g = clamp_0_100( g_rgb.g + g_rgb.dir );
            if ( d_b ) g_rgb.b = clamp_0_100( g_rgb.b + g_rgb.dir );

            xSemaphoreGive( g_rgb_mtx );
        }

        prev_mode = d_mode;
        vTaskDelay( pdMS_TO_TICKS( 25 ) );
    }
}

static void task_rgb_pwm( void *pv )
{
    (void)pv;
    int acc_r = 0, acc_g = 0, acc_b = 0;

    while ( 1 )
    {
        int r = 0, g = 0, b = 0;
        if ( xSemaphoreTake( g_rgb_mtx, portMAX_DELAY ) == pdTRUE )
        {
            r = g_rgb.r;
            g = g_rgb.g;
            b = g_rgb.b;
            xSemaphoreGive( g_rgb_mtx );
        }

        g_rgb_r.write( dsm_pwm_step( r, acc_r ) );
        g_rgb_g.write( dsm_pwm_step( g, acc_g ) );
        g_rgb_b.write( dsm_pwm_step( b, acc_b ) );

        vTaskDelay( 1 );
    }
}

#endif // AKTIVNI_ULOHA == 3

// ==========================================================================
// ULOHA 4: ZELEZNICNI SEMAFOR S PWM (protifaze + zastaveni na 50 %)
// Tlacitka: P3_20 (stop pri rozsvaceni leve na 50 %), P3_21 (stop pri zhasinani leve na 50 %)
// ==========================================================================
#if AKTIVNI_ULOHA == 4

enum RailStopReq {
    RAIL_STOP_NONE = 0,
    RAIL_STOP_RISE_50,
    RAIL_STOP_FALL_50
};

static volatile int g_left_duty  = 0;
static volatile int g_right_duty = 0;
static volatile RailStopReq g_stop_req = RAIL_STOP_NONE;
static volatile bool g_rail_paused = false;

static void task_rail_buttons( void *pv )
{
    (void)pv;
    bool prev1 = false, prev2 = false;

    while ( 1 )
    {
        bool b1 = ( g_but_P3_20.read() == 0 );
        bool b2 = ( g_but_P3_21.read() == 0 );

        if ( ( b1 && !prev1 ) || ( b2 && !prev2 ) )
        {
            if ( g_rail_paused ) {
                g_stop_req = RAIL_STOP_NONE;
                g_rail_paused = false;
            } else {
                if ( b1 && !prev1 ) g_stop_req = RAIL_STOP_RISE_50;
                if ( b2 && !prev2 ) g_stop_req = RAIL_STOP_FALL_50;
            }
        }

        prev1 = b1;
        prev2 = b2;
        vTaskDelay( pdMS_TO_TICKS( 20 ) );
    }
}

static void task_rail_logic( void *pv )
{
    (void)pv;

    // 2 kratka bliknuti leve LED na plny jas (100 %)
    for ( int i = 0; i < 2; i++ ) {
        g_left_duty = 100;
        g_right_duty = 0;
        vTaskDelay( pdMS_TO_TICKS( 150 ) );
        g_left_duty = 0;
        vTaskDelay( pdMS_TO_TICKS( 150 ) );
    }

    int left = 0;
    int dir = +1; // +1 = leva se rozsvaci (0 -> 100), -1 = leva zhasina (100 -> 0)

    while ( 1 )
    {
        if ( !g_rail_paused )
        {
            if ( g_stop_req == RAIL_STOP_RISE_50 && dir > 0 && left >= 50 ) {
                left = 50;
                g_left_duty = 50;
                g_right_duty = 50;
                g_stop_req = RAIL_STOP_NONE;
                g_rail_paused = true;
            } else if ( g_stop_req == RAIL_STOP_FALL_50 && dir < 0 && left <= 50 ) {
                left = 50;
                g_left_duty = 50;
                g_right_duty = 50;
                g_stop_req = RAIL_STOP_NONE;
                g_rail_paused = true;
            } else {
                left += dir;
                if ( left >= 100 ) {
                    left = 100;
                    dir = -1;
                } else if ( left <= 0 ) {
                    left = 0;
                    dir = +1;
                }
                g_left_duty  = left;
                g_right_duty = 100 - left;
            }
        }

        vTaskDelay( pdMS_TO_TICKS( 15 ) );
    }
}

static void task_rail_pwm( void *pv )
{
    (void)pv;
    int acc_l = 0, acc_r = 0;

    while ( 1 )
    {
        g_red_led[0].write( dsm_pwm_step( g_left_duty,  acc_l ) );
        g_red_led[1].write( dsm_pwm_step( g_right_duty, acc_r ) );
        vTaskDelay( 1 );
    }
}

#endif // AKTIVNI_ULOHA == 4

// ==========================================================================
// MAIN
// ==========================================================================
int main( void )
{
    PRINTF( "Start ulohy %d\r\n", AKTIVNI_ULOHA );

#if AKTIVNI_ULOHA == 1
    g_snake_q = xQueueCreate( 8, sizeof( SnakeCmd ) );
    xTaskCreate( task_snake_buttons, "btn1", configMINIMAL_STACK_SIZE + 128, NULL, NORMAL_TASK_PRIORITY, NULL );
    xTaskCreate( task_snake_move,    "snk1", configMINIMAL_STACK_SIZE + 128, NULL, NORMAL_TASK_PRIORITY, NULL );

#elif AKTIVNI_ULOHA == 2
    g_snake_pwm_q = xQueueCreate( 8, sizeof( SnakePwmCmd ) );
    xTaskCreate( task_snake_pwm_buttons, "btn2", configMINIMAL_STACK_SIZE + 128, NULL, NORMAL_TASK_PRIORITY, NULL );
    xTaskCreate( task_snake_pwm_move,    "snk2", configMINIMAL_STACK_SIZE + 128, NULL, NORMAL_TASK_PRIORITY, NULL );
    xTaskCreate( task_snake_pwm_led,     "pwm2", configMINIMAL_STACK_SIZE + 128, NULL, HIGH_TASK_PRIORITY, NULL );

#elif AKTIVNI_ULOHA == 3
    g_rgb_mtx = xSemaphoreCreateMutex();
    xTaskCreate( task_rgb_buttons, "rgb_b", configMINIMAL_STACK_SIZE + 128, NULL, NORMAL_TASK_PRIORITY, NULL );
    xTaskCreate( task_rgb_pwm,     "rgb_p", configMINIMAL_STACK_SIZE + 128, NULL, HIGH_TASK_PRIORITY, NULL );

#elif AKTIVNI_ULOHA == 4
    xTaskCreate( task_rail_buttons, "rl_b", configMINIMAL_STACK_SIZE + 128, NULL, NORMAL_TASK_PRIORITY, NULL );
    xTaskCreate( task_rail_logic,   "rl_l", configMINIMAL_STACK_SIZE + 128, NULL, NORMAL_TASK_PRIORITY, NULL );
    xTaskCreate( task_rail_pwm,     "rl_p", configMINIMAL_STACK_SIZE + 128, NULL, HIGH_TASK_PRIORITY, NULL );
#endif

    vTaskStartScheduler();

    while ( 1 ) {}
    return 0;
}
