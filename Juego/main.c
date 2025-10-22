/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : Main program body simplificado
 ******************************************************************************
 * @attention
 *
 * Copyright (c) 2024 STMicroelectronics.
 * All rights reserved.
 *
 ******************************************************************************
 */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "fatfs.h"
#include "fatfs_sd.h"
#include "string.h"
#include "stdio.h"
#include "ili9341.h"
#include "bitmaps.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "colisiones.h"


/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
SPI_HandleTypeDef hspi1;
FATFS fs;
FATFS *pfs;
FIL fil;
FRESULT fres;
DWORD fre_clust;
uint32_t totalSpace, freeSpace;
char buffer[100];

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* Copia limpia del fondo actual (nivel 1) */
const uint8_t fondoSprite[32 * 32 * 2];

typedef enum {
    PANTALLA_MENU,
    PANTALLA_NIVEL1,
	PANTALLA_FINAL
} Pantalla;

#define DEADZONE 100
#define MAX_ANALOG 4095
#define CENTER 1850

#define EN_SUELO 0
#define SALTANDO 1
#define CAYENDO 2

SPI_HandleTypeDef hspi1;

UART_HandleTypeDef huart4;
UART_HandleTypeDef huart2;

extern uint8_t fondo[];
extern uint8_t nivel1[];
extern uint8_t final[];

extern uint8_t Fireboy[];
extern uint8_t Watergirl[];

extern uint8_t Fcaminando[];
extern uint8_t Wcaminando[];

extern uint8_t Fsalto[];
extern uint8_t Wsalto[];

extern uint8_t Fcaida[];
extern uint8_t Wcaida[];

extern uint8_t fuegoD[];
extern uint8_t aguaD[];

int x_F = 280, y_F = 31.5, vel_F = 0;
int x_W = 20, y_W = 128, vel_W = 0;

int direccionF = 1; // 1 = derecha, -1 = izquierda
int direccionW = 1; // 1 = derecha, -1 = izquierda

int xValue_F = CENTER;
int xValue_W = CENTER;

Pantalla pantalla_actual = PANTALLA_MENU;

typedef struct {
    char emisorID[5];
    int xValue;
    uint8_t botonState;
} struct_message;

struct_message datosRecibidos;

uint8_t rxByte;
char uartBuffer[64];
int uartIndex = 0;

int estadoF = EN_SUELO;
int estadoW = EN_SUELO;
int alturaMaximaF = 8;
int alturaMaximaW = 8;
int velocidadSaltoF = 5;
int velocidadSaltoW = 5;

uint8_t saltoF_Trigger = 0;
uint8_t saltoW_Trigger = 0;

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_SPI1_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_UART4_Init(void);
/* USER CODE BEGIN PFP */
void EnviarMensaje(char *msg);
int BotonPresionado(void);
void EsperarBotonSoltado(void);
void ProcesarEntrada(void);
void MoverSprites(void);
void MoverVertical(int *x, int *y, int ancho, int alto, int *estado, int *inicioSaltoY, int alturaMax, int velocidad);

void SystemClock_Config(void);
void MX_GPIO_Init(void);
void MX_SPI1_Init(void);
void MX_USART2_UART_Init(void);
void MX_UART4_Init(void);

/* USER CODE BEGIN PFP */
void DibujarDiamantes(void);
void VerificarRecoleccion(void);
void VerificarMuerte(void);
void VerificarFinal(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
void EnviarMensaje(char *msg) {
    HAL_UART_Transmit(&huart2, (uint8_t*)msg, strlen(msg), HAL_MAX_DELAY);
}

int BotonPresionado(void) {
    static uint8_t estadoAnterior = 1;
    uint8_t estadoActual = HAL_GPIO_ReadPin(BS_GPIO_Port, BS_Pin);

    if (estadoAnterior == 1 && estadoActual == 0) {
        HAL_Delay(50);
        estadoAnterior = 0;
        return 1;
    }
    if (estadoActual == 1) estadoAnterior = 1;

    return 0;
}

void EsperarBotonSoltado(void) {
    while (HAL_GPIO_ReadPin(BS_GPIO_Port, BS_Pin) == GPIO_PIN_RESET) {
        HAL_Delay(10);
    }
}

void ProcesarEntrada(void) {
    int deltaF = xValue_F - CENTER;
    vel_F = (abs(deltaF) > DEADZONE) ? (deltaF * 10) / (MAX_ANALOG - CENTER) : 0;

    int deltaW = xValue_W - CENTER;
    vel_W = (abs(deltaW) > DEADZONE) ? (deltaW * 10) / (MAX_ANALOG - CENTER) : 0;
}

// ============================================================
// Funciones de colisión simplificada
// ============================================================
int BloqueSolido(int x, int y) {
    if (x < 0 || y < 0 || x >= MAP_W * TILE || y >= MAP_H * TILE)
        return 1;
    int tileX = x / TILE;
    int tileY = y / TILE;
    // Asumimos que TILE y las dimensiones del mapa están definidas en colisiones.h
    uint8_t t = colisionNivel1[tileY][tileX];
    return (t == 1); // 1 = bloque sólido
}

int ColisionaRectangulo(int x, int y, int w, int h) {
    return (
        BloqueSolido(x, y) ||
        BloqueSolido(x + w - 1, y) ||
        BloqueSolido(x, y + h - 1) ||
        BloqueSolido(x + w - 1, y + h - 1)
    );
}

// ============================================================
// Movimiento vertical simplificado
// ============================================================
// Variables globales (pueden ir arriba del todo)
int inicioSaltoY_F = 0;
int inicioSaltoY_W = 0;

void MoverVertical(int *x, int *y, int ancho, int alto, int *estado, int *inicioSaltoY, int alturaMax, int velocidad) {
    // ... (El cuerpo de MoverVertical se mantiene igual) ...
    // Si el jugador está saltando
    if (*estado == SALTANDO) {
        for (int i = 0; i < velocidad; i++) {
            // Calcula siguiente posición (sube un píxel)
            int nuevoY = *y - 1;

            // Verifica colisión con el techo
            if (ColisionaRectangulo(*x, nuevoY, ancho, alto)) {
                *estado = CAYENDO;
                break;
            }

            // Verifica que no pase la altura máxima desde donde saltó
            if (nuevoY <= (*inicioSaltoY - alturaMax)) {
                *estado = CAYENDO;
                break;
            }

            // Si no hay colisión ni límite, actualiza posición
            *y = nuevoY;
        }
    }

    // Si el jugador está cayendo
    else if (*estado == CAYENDO) {
        for (int i = 0; i < velocidad; i++) {
            int nuevoY = *y + 1;

            // Si colisiona con el suelo, se detiene
            if (ColisionaRectangulo(*x, nuevoY, ancho, alto)) {
                *estado = EN_SUELO;
                break;
            }

            // Si no colisiona, sigue cayendo
            *y = nuevoY;
        }
    }
    else if (*estado == EN_SUELO) {
        // Si no hay suelo debajo, empieza a caer
        if (!ColisionaRectangulo(*x, *y + 1, ancho, alto)) {
            *estado = CAYENDO;
        }
    }
}


/**
 * @brief Función para borrar un área usando el fondo nivel1.
 * @param x X inicial del área a borrar.
 * @param y Y inicial del área a borrar.
 * @param w Ancho del área.
 * @param h Alto del área.
 */
void BorrarFondo(int x, int y, int w, int h) {
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x + w > 320) w = 320 - x;
    if (y + h > 240) h = 240 - y;

    if (w <= 0 || h <= 0) return;

    // Calcular el desplazamiento en el array nivel1. * 2 por 2 bytes/píxel (RGB565)
    const uint32_t offset = (y * 320 + x) * 2;

    // Redibujar el fragmento del bitmap de fondo
    // ¡Usa la LCD_Bitmap CORREGIDA!
    LCD_Bitmap(x, y, w, h, &nivel1[offset]);
}

/**
 * @brief Borra el área ocupada por un sprite móvil, ajustando la posición para centrar el borrado.
 * @param x_ant Posición X anterior (esquina superior izquierda de la caja de colisión).
 * @param y_ant Posición Y anterior.
 * @param ancho_max Ancho máximo del sprite de movimiento (ej. 28px).
 * @param alto_max Alto máximo del sprite de movimiento (ej. 37px).
 * @param ancho_base Ancho del sprite estático (ej. 16px).
 */
void BorrarAreaSpriteCentrado(int x_ant, int y_ant, int ancho_max, int alto_max, int ancho_base) {
    // Calcular el margen extra a la izquierda debido a un sprite más ancho
    int margen_extra = (ancho_max - ancho_base) / 2;

    // Si el sprite no está perfectamente centrado, añadimos un pequeño margen de seguridad
    int SHIFT_SEGURIDAD = margen_extra + 2;

    int x_borrado = x_ant - SHIFT_SEGURIDAD;
    int y_borrado = y_ant;
    int w_borrado = ancho_max + 2 * SHIFT_SEGURIDAD; // Ancho del sprite + márgenes de seguridad
    int h_borrado = alto_max;

    BorrarFondo(x_borrado, y_borrado, w_borrado, h_borrado);
}


// ============================================================
// Movimiento completo de sprites (CON CORRECCIÓN DE ESTELA)
// ============================================================
void MoverSprites(void) {
    ProcesarEntrada();

    // Dimensiones de Colisión
    const int anchoColisionF = 16, altoColisionF = 28;
    const int anchoColisionW = 16, altoColisionW = 24;

    // Dimensiones MÁXIMAS de los sprites para el borrado
    const int altoMaxF = 30; // Altura máxima Fireboy
    const int altoMaxW = 37; // Altura máxima Watergirl

    // Márgen de seguridad fijo: 10px a cada lado del punto de colisión.
    const int SHIFT_SEGURIDAD = 10;

    // Guardar posiciones anteriores
    static int xF_anterior = 280, yF_anterior = 31;
    static int xW_anterior = 20, yW_anterior = 128;

    // --- 1. Borrado de Sprites Anteriores (BORRADO AGRESIVO) ---
    // Esto asegura que el área del sprite más grande sea borrada.

    if (x_F != xF_anterior || y_F != yF_anterior) {
        // Borrado Fireboy: Margen de 10px a cada lado de la caja de colisión.
        int x_borrado = xF_anterior - SHIFT_SEGURIDAD;
        int w_borrado = anchoColisionF + 2 * SHIFT_SEGURIDAD; // 16 + 20 = 36px
        BorrarFondo(x_borrado, yF_anterior, w_borrado, altoMaxF);
    }

    if (x_W != xW_anterior || y_W != yW_anterior) {
        // Borrado Watergirl: Margen de 10px a cada lado de la caja de colisión.
        int x_borrado = xW_anterior - SHIFT_SEGURIDAD;
        int w_borrado = anchoColisionW + 2 * SHIFT_SEGURIDAD; // 16 + 20 = 36px
        BorrarFondo(x_borrado, yW_anterior, w_borrado, altoMaxW);
    }


    // --- 2. Redibujar diamantes y otros elementos de fondo ---
    DibujarDiamantes();


    // --- 3. Movimiento y Dibujo de FIREBOY (con ajustes visuales) ---

    int nuevoXF = x_F + vel_F;
    if (!ColisionaRectangulo(nuevoXF, y_F, anchoColisionF, altoColisionF))
        x_F = nuevoXF;

    if (vel_F > 0) direccionF = 1;
    else if (vel_F < 0) direccionF = -1;

    if (saltoF_Trigger && estadoF == EN_SUELO) {
        estadoF = SALTANDO;
        inicioSaltoY_F = y_F;
        saltoF_Trigger = 0;
    }

    MoverVertical(&x_F, &y_F, anchoColisionF, altoColisionF, &estadoF, &inicioSaltoY_F, 18, 5);

    int x_drawF = x_F;
    if (estadoF == EN_SUELO && vel_F != 0) x_drawF = x_F - 3;

    if (estadoF == SALTANDO)
        LCD_Sprite(x_drawF, y_F, 15, 20, Fsalto, 1, 0, (direccionF == 1) ? 0 : 1, 0);
    else if (estadoF == CAYENDO)
        LCD_Sprite(x_drawF, y_F, 16, 30, Fcaida, 3, (x_F / 10) % 3, (direccionF == 1) ? 0 : 1, 0);
    else {
        if (vel_F != 0)
            LCD_Sprite(x_drawF, y_F, 22, 21, Fcaminando, 3, (x_F / 10) % 3, (direccionF == 1) ? 0 : 1, 0);
        else
            LCD_Bitmap_Transparent(x_F, y_F, anchoColisionF, altoColisionF, Fireboy, 0x0000);
    }

    // --- 4. Movimiento y Dibujo de WATERGIRL (con ajustes visuales) ---

    int nuevoXW = x_W + vel_W;
    if (!ColisionaRectangulo(nuevoXW, y_W, anchoColisionW, altoColisionW))
        x_W = nuevoXW;

    if (vel_W > 0) direccionW = 1;
    else if (vel_W < 0) direccionW = -1;

    if (saltoW_Trigger && estadoW == EN_SUELO) {
        estadoW = SALTANDO;
        inicioSaltoY_W = y_W;
        saltoW_Trigger = 0;
    }

    MoverVertical(&x_W, &y_W, anchoColisionW, altoColisionW, &estadoW, &inicioSaltoY_W, 18, 5);

    int x_drawW = x_W;
    if (estadoW == EN_SUELO && vel_W != 0) x_drawW = x_W - 6;

    if (estadoW == SALTANDO)
        LCD_Sprite(x_drawW, y_W, 16, 24, Wsalto, 1, 0, (direccionW == 1) ? 0 : 1, 0);
    else if (estadoW == CAYENDO)
        LCD_Sprite(x_drawW, y_W, 20, 37, Wcaida, 3, (x_W / 10) % 3, (direccionW == 1) ? 0 : 1, 0);
    else {
        if (vel_W != 0)
            LCD_Sprite(x_drawW, y_W, 28, 24, Wcaminando, 3, (x_W / 10) % 3, (direccionW == 1) ? 0 : 1, 0);
        else
            LCD_Bitmap_Transparent(x_W, y_W, anchoColisionW, altoColisionW, Watergirl, 0x0000);
    }

    // --- 5. Verificaciones y Actualización de Posiciones ---
    VerificarRecoleccion();
    VerificarMuerte();
    VerificarFinal();

    xF_anterior = x_F;
    yF_anterior = y_F;
    xW_anterior = x_W;
    yW_anterior = y_W;
}


/* CALLBACK UART4 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart) {
    if (huart->Instance == UART4) {
        if (rxByte != '\n' && uartIndex < sizeof(uartBuffer) - 1) {
            uartBuffer[uartIndex++] = rxByte;
        } else {
            uartBuffer[uartIndex] = '\0';
            uartIndex = 0;

            char emisor[5];
            int xVal, boton;

            if (sscanf(uartBuffer, "[%4[^]]] X: %d | Botón: %d", emisor, &xVal, &boton) == 3) {
                // Variables estáticas para detectar flanco de botón (presionado)
                static uint8_t botonF_Ant = 0;
                static uint8_t botonW_Ant = 0;

                // ---------------- FIREBOY ----------------
                if (strcmp(emisor, "ESP1") == 0) {
                    xValue_F = xVal;

                    // --- Cambios de pantalla ---
                    if (pantalla_actual == PANTALLA_MENU && boton == 1 && !botonF_Ant) {
                        pantalla_actual = PANTALLA_NIVEL1;
                    }
                    else if (pantalla_actual == PANTALLA_FINAL && boton == 1 && !botonF_Ant) {
                        pantalla_actual = PANTALLA_MENU;
                    }
                    // --- Movimiento / salto ---
                    else if (pantalla_actual == PANTALLA_NIVEL1 && boton == 1 && !botonF_Ant) {
                        saltoF_Trigger = 1;
                    }

                    botonF_Ant = boton;
                }

                // ---------------- WATERGIRL ----------------
                else if (strcmp(emisor, "ESP2") == 0) {
                    xValue_W = xVal;

                    // --- Cambios de pantalla ---
                    if (pantalla_actual == PANTALLA_MENU && boton == 1 && !botonW_Ant) {
                        pantalla_actual = PANTALLA_NIVEL1;
                    }
                    else if (pantalla_actual == PANTALLA_FINAL && boton == 1 && !botonW_Ant) {
                        pantalla_actual = PANTALLA_MENU;
                    }
                    // --- Movimiento / salto ---
                    else if (pantalla_actual == PANTALLA_NIVEL1 && boton == 1 && !botonW_Ant) {
                        saltoW_Trigger = 1;
                    }

                    botonW_Ant = boton;
                }

                // Guardar datos recibidos (por si los usas en otra parte)
                strcpy(datosRecibidos.emisorID, emisor);
                datosRecibidos.xValue = (strcmp(emisor, "ESP1") == 0) ? xValue_F : xValue_W;
                datosRecibidos.botonState = boton;
            }

            // Eco por UART2 (depuración)
            HAL_UART_Transmit(&huart2, (uint8_t *)uartBuffer, strlen(uartBuffer), HAL_MAX_DELAY);
            HAL_UART_Transmit(&huart2, (uint8_t *)"\r\n", 2, HAL_MAX_DELAY);
        }

        // Reactivar recepción
        HAL_UART_Receive_IT(&huart4, &rxByte, 1);
    }
}




/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_SPI1_Init();
  MX_USART2_UART_Init();
  MX_UART4_Init();
  MX_FATFS_Init();
  /* USER CODE BEGIN 2 */
  LCD_Init();
  LCD_Clear(0x0000);


  EnviarMensaje("Sistema iniciado correctamente\r\n");

  HAL_UART_Receive_IT(&huart4, &rxByte, 1);

  Pantalla pantalla_anterior = -1;
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */
	  if (pantalla_actual != pantalla_anterior) {
	          pantalla_anterior = pantalla_actual;
	          LCD_Clear(0x0000); // 🔹 Limpia la pantalla antes de dibujar la nueva

	          switch (pantalla_actual) {
	              case PANTALLA_MENU:
	                  LCD_Bitmap(0, 0, 320, 240, fondo);
	                  LCD_Bitmap_Transparent(265, 200, 16, 24, Watergirl, 0x0000);
	                  LCD_Bitmap_Transparent(50, 196, 16, 28, Fireboy, 0x0000);
	                  LCD_Print("PLAY", 129, 127, 2, 0xDDC0, LCD_TRANSPARENT);
	                  break;

	              case PANTALLA_NIVEL1:
	                  // ILI9341_DrawBitmap(0, 0, nivel1); // Se usa LCD_Bitmap si no hay ILI9341_DrawBitmap
	                  LCD_Bitmap(0, 0, 320, 240, nivel1);
	                  // Restaurar posiciones iniciales
	                  x_F = 280; y_F = 31; vel_F = 0; estadoF = EN_SUELO;
	                  x_W = 20; y_W = 128; vel_W = 0; estadoW = EN_SUELO;

	                  // Dibujar personajes en posición inicial
	                  LCD_Bitmap_Transparent(x_W, y_W, 16, 24, Watergirl, 0x0000);
	                  LCD_Bitmap_Transparent(x_F, y_F, 16, 28, Fireboy, 0x0000);

	                  // Dibujar diamantes iniciales
	                  DibujarDiamantes();
	                  break;

	              case PANTALLA_FINAL:
	                  LCD_Bitmap(0, 0, 320, 240, final);
	                  LCD_Print("Felicidades", 120, 100, 1, 0xDDC0, LCD_TRANSPARENT);
	                  LCD_Print("Presiona boton", 110, 140, 1, 0xDDC0, LCD_TRANSPARENT);
	                  LCD_Print("para volver al menu", 90, 150, 1, 0xDDC0, LCD_TRANSPARENT);
	                  break;
	          }
	      }

	      if (pantalla_actual == PANTALLA_NIVEL1) {
	          MoverSprites();
	          HAL_Delay(20);
	      }
    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE3);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 8;
  RCC_OscInitStruct.PLL.PLLN = 80;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 2;
  RCC_OscInitStruct.PLL.PLLR = 2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief SPI1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI1_Init(void)
{

  /* USER CODE BEGIN SPI1_Init 0 */

  /* USER CODE END SPI1_Init 0 */

  /* USER CODE BEGIN SPI1_Init 1 */

  /* USER CODE END SPI1_Init 1 */
  /* SPI1 parameter configuration*/
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_2;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI1_Init 2 */

  /* USER CODE END SPI1_Init 2 */

}

/**
  * @brief UART4 Initialization Function
  * @param None
  * @retval None
  */
static void MX_UART4_Init(void)
{

  /* USER CODE BEGIN UART4_Init 0 */

  /* USER CODE END UART4_Init 0 */

  /* USER CODE BEGIN UART4_Init 1 */

  /* USER CODE END UART4_Init 1 */
  huart4.Instance = UART4;
  huart4.Init.BaudRate = 115200;
  huart4.Init.WordLength = UART_WORDLENGTH_8B;
  huart4.Init.StopBits = UART_STOPBITS_1;
  huart4.Init.Parity = UART_PARITY_NONE;
  huart4.Init.Mode = UART_MODE_TX_RX;
  huart4.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart4.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart4) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN UART4_Init 2 */

  /* USER CODE END UART4_Init 2 */

}

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{

  /* USER CODE BEGIN USART2_Init 0 */

  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */

  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART2_Init 2 */

  /* USER CODE END USART2_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */
  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOC, LCD_RST_Pin|LCD_D1_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, LCD_RD_Pin|LCD_WR_Pin|LCD_RS_Pin|LCD_D7_Pin
                          |LCD_D0_Pin|LCD_D2_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, LCD_CS_Pin|LCD_D6_Pin|LCD_D3_Pin|LCD_D5_Pin
                          |LCD_D4_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(SD_SS_GPIO_Port, SD_SS_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin : BS_Pin */
  GPIO_InitStruct.Pin = BS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(BS_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : LCD_RST_Pin LCD_D1_Pin */
  GPIO_InitStruct.Pin = LCD_RST_Pin|LCD_D1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pins : LCD_RD_Pin LCD_WR_Pin LCD_RS_Pin LCD_D7_Pin
                           LCD_D0_Pin LCD_D2_Pin */
  GPIO_InitStruct.Pin = LCD_RD_Pin|LCD_WR_Pin|LCD_RS_Pin|LCD_D7_Pin
                          |LCD_D0_Pin|LCD_D2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pins : LCD_CS_Pin LCD_D6_Pin LCD_D3_Pin LCD_D5_Pin
                           LCD_D4_Pin */
  GPIO_InitStruct.Pin = LCD_CS_Pin|LCD_D6_Pin|LCD_D3_Pin|LCD_D5_Pin
                          |LCD_D4_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : SD_SS_Pin */
  GPIO_InitStruct.Pin = SD_SS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_MEDIUM;
  HAL_GPIO_Init(SD_SS_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */
  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
/* ============================================================
 * FUNCIONES DE COLISIÓN Y JUEGO
 * ============================================================ */

// devuelve el tipo de tile en la coordenada de píxel (x,y)
// devuelve 0 si está fuera del mapa (espacio vacío)
int TileTipoEnPixel(int x, int y) {
    // TILE, MAP_W, MAP_H deben estar definidos en colisiones.h
    int tx = x / TILE;
    int ty = y / TILE;
    if (tx < 0 || tx >= MAP_W || ty < 0 || ty >= MAP_H)
        return 0; // fuera -> vacío
    return colisionNivel1[ty][tx];
}

void VerificarMuerte(void) {
    const int anchoF = 16, altoF = 28;
    const int anchoW = 16, altoW = 24;

    // ---- FIREBOY ----
    // Revisar debajo
    int tipoF_pies = TileTipoEnPixel(x_F + anchoF / 2, y_F + altoF - 1);

    // Revisar al frente (solo si se está moviendo o quieto sobre el peligro)
    int x_frenteF = x_F + (direccionF > 0 ? anchoF - 1 : 0);
    int y_medioF = y_F + altoF / 2;
    int tipoF_frente = TileTipoEnPixel(x_frenteF, y_medioF);

    // Muerte por agua (tipo 3) si toca con los pies o el cuerpo
    if (tipoF_pies == 3 || tipoF_frente == 3) {
        EnviarMensaje("🔥 Fireboy murio (agua)\r\n");
        // Reiniciar posiciones
        x_F = 280;
        y_F = 31;
        vel_F = 0;
        estadoF = EN_SUELO;
        HAL_Delay(500);

        // Redibujar todo el nivel
        LCD_Bitmap(0, 0, 320, 240, nivel1);
        DibujarDiamantes();
    }

    // ---- WATERGIRL ----
    // Revisar debajo
    int tipoW_pies = TileTipoEnPixel(x_W + anchoW / 2, y_W + altoW - 1);

    // Revisar al frente
    int x_frenteW = x_W + (direccionW > 0 ? anchoW - 1 : 0);
    int y_medioW = y_W + altoW / 2;
    int tipoW_frente = TileTipoEnPixel(x_frenteW, y_medioW);

    // Muerte por lava (tipo 2) si toca con los pies o el cuerpo
    if (tipoW_pies == 2 || tipoW_frente == 2) {
        EnviarMensaje("💧 Watergirl murio (lava)\r\n");
        // Reiniciar posiciones
        x_W = 20;
        y_W = 128;
        vel_W = 0;
        estadoW = EN_SUELO;
        HAL_Delay(500);

        // Redibujar todo el nivel
        LCD_Bitmap(0, 0, 320, 240, nivel1);
        DibujarDiamantes();
    }
}

// ============================================================
// FUNCIÓN PARA DETECTAR SI AMBOS ESTÁN EN SUS ZONAS FINALES
// ============================================================
int SpriteEnZonaFinal(int x, int y, int w, int h, int col_min, int col_max, int fila_min, int fila_max) {
    // Conversión de píxeles a tiles
    int x1 = x / TILE;
    int x2 = (x + w - 1) / TILE;
    int y1 = y / TILE;
    int y2 = (y + h - 1) / TILE;

    if (x2 < col_min || x1 > col_max) return 0;
    if (y2 < fila_min || y1 > fila_max) return 0;
    return 1;
}


void VerificarFinal(void) {
    if (pantalla_actual != PANTALLA_NIVEL1) return;

    // Fireboy (rojo): Tiled X: 34-39, Tiled Y: 12-17
    int fireboy_en_rango = SpriteEnZonaFinal(x_F, y_F, 16, 28, 34, 39, 12, 17);

    // Watergirl (azul): Tiled X: 6-11, Tiled Y: 27-29
    int watergirl_en_rango = SpriteEnZonaFinal(x_W, y_W, 16, 24, 6, 11, 27, 29);

    if (fireboy_en_rango && watergirl_en_rango) {
        pantalla_actual = PANTALLA_FINAL;
        EnviarMensaje("🎉 Nivel completado: ambos llegaron a su salida\r\n");
    }
}


void DibujarDiamantes(void) {
    for (int i = 0; i < NUM_DIAMANTES; i++) {
        if (diamantes[i].activo) {
            // El color de transparencia (0x0000) debe ser constante en ambos bitmaps
            if (diamantes[i].tipo == 1) // Fuego
                LCD_Bitmap_Transparent(diamantes[i].x, diamantes[i].y, 15, 12, fuegoD, 0x0000);
            else // Agua (tipo 0)
                LCD_Bitmap_Transparent(diamantes[i].x, diamantes[i].y, 15, 12, aguaD, 0x0000);
        }
    }
}

void VerificarRecoleccion(void) {
    for (int i = 0; i < NUM_DIAMANTES; i++) {
        if (diamantes[i].activo) {

            // Diamante de Fuego (tipo 1) y Fireboy
            if (diamantes[i].tipo == 1 &&
                abs(x_F - diamantes[i].x) < 10 &&
                abs(y_F - diamantes[i].y) < 10) {
                diamantes[i].activo = 0;
                EnviarMensaje("🔥 Diamante de fuego recogido\r\n");

                // BORRAR el diamante
                BorrarFondo(diamantes[i].x, diamantes[i].y, 15, 12);
            }
            // Diamante de Agua (tipo 0) y Watergirl
            if (diamantes[i].tipo == 0 &&
                abs(x_W - diamantes[i].x) < 10 &&
                abs(y_W - diamantes[i].y) < 10) {
                diamantes[i].activo = 0;
                EnviarMensaje("💧 Diamante de agua recogido\r\n");

                // BORRAR el diamante
                BorrarFondo(diamantes[i].x, diamantes[i].y, 15, 12);
            }
        }
    }
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
	__disable_irq();
	while (1) {}
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
