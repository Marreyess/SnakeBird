#include "raylib.h"
#include "raymath.h"
#include <stdlib.h>
#include <time.h>

#define TILE_SIZE   40
#define GRID_WIDTH  20
#define GRID_HEIGHT 15
#define MAX_BODY    50
#define FRUIT_COUNT 4   // 3 normales + 1 especial

typedef struct { Vector2 pos; } Segment;

typedef struct {
    Segment body[MAX_BODY];
    int length;
} Snakebird;

typedef struct {
    Vector2 pos;
    bool active;
    int growth;     // cuánto crece al comerla
    Color color;    // color para dibujarla
} Fruit;

typedef struct { Rectangle rect; } Platform;

typedef struct {
    Vector2 cell;   // celda del agujero
    bool visible;   // aparece cuando ya no quedan frutas
} Goal;

typedef enum { PLAYING, WON } GameState;

// ------------------------------------------------------------
// UTILIDADES
// ------------------------------------------------------------
static bool CellInsideGrid(Vector2 c) {
    return c.x >= 0 && c.x < GRID_WIDTH && c.y >= 0 && c.y < GRID_HEIGHT;
}

static bool CellOverlapsPlatforms(Vector2 cell, Platform *platforms, int platformCount) {
    for (int i = 0; i < platformCount; i++) {
        Rectangle r = platforms[i].rect;
        if (cell.x * TILE_SIZE >= r.x && cell.x * TILE_SIZE < r.x + r.width &&
            cell.y * TILE_SIZE >= r.y && cell.y * TILE_SIZE < r.y + r.height) {
            return true;
        }
    }
    return false;
}

static bool CellOverlapsSnake(Vector2 cell, Snakebird *snake) {
    for (int i = 0; i < snake->length; i++) {
        if (Vector2Equals(cell, snake->body[i].pos)) return true;
    }
    return false;
}

static Vector2 RandomFreeCell(Snakebird *snake, Platform *platforms, int platformCount) {
    Vector2 cell = {0};
    int tries = 0;
    do {
        cell = (Vector2){ rand() % GRID_WIDTH, rand() % (GRID_HEIGHT - 2) }; // evita el piso
        tries++;
        if (tries > 300) break;
    } while (CellOverlapsSnake(cell, snake) || CellOverlapsPlatforms(cell, platforms, platformCount));
    return cell;
}

static bool CheckCollisionWithPlatforms(Vector2 next, Platform *platforms, int count) {
    for (int i = 0; i < count; i++) {
        Rectangle r = platforms[i].rect;
        if (next.x * TILE_SIZE >= r.x && next.x * TILE_SIZE < r.x + r.width &&
            next.y * TILE_SIZE >= r.y && next.y * TILE_SIZE < r.y + r.height) {
            return true;
        }
    }
    return false;
}

// si excludeTail es true, no considera la última pieza (permite moverse a la celda de la cola si no crece)
static bool CheckCollisionWithBody(Vector2 next, Snakebird *snake, bool excludeTail) {
    int limit = snake->length - (excludeTail ? 1 : 0);
    for (int i = 0; i < limit; i++) {
        if (snake->body[i].pos.x == next.x && snake->body[i].pos.y == next.y) return true;
    }
    return false;
}

// ¿Algún segmento tiene apoyo justo debajo? (piso, plataforma o cuerpo)
static bool HasSupport(Snakebird *snake, Platform *platforms, int platformCount) {
    for (int i = 0; i < snake->length; i++) {
        Vector2 below = (Vector2){ snake->body[i].pos.x, snake->body[i].pos.y + 1 };
        // piso de la grilla
        if (below.y >= GRID_HEIGHT) return true;
        // plataformas
        if (CellOverlapsPlatforms(below, platforms, platformCount)) return true;
        // cuerpo
        for (int j = 0; j < snake->length; j++) {
            if (i != j && Vector2Equals(below, snake->body[j].pos)) return true;
        }
    }
    return false;
}

// Simula si, tras mover, habría apoyo; útil para “no volar” al subir
static bool WouldHaveSupportAfterMove(Snakebird *snake, Vector2 dir, Platform *platforms, int platformCount) {
    Snakebird tmp = *snake;
    for (int i = tmp.length - 1; i > 0; i--) tmp.body[i].pos = tmp.body[i - 1].pos;
    tmp.body[0].pos = Vector2Add(tmp.body[0].pos, dir);
    return HasSupport(&tmp, platforms, platformCount);
}

// Devuelve crecimiento si hay fruta en nextHead y la “come” (la desactiva)
static int EatFruitIfAny(Vector2 nextHead, Fruit *fruits, int fruitsCount) {
    for (int i = 0; i < fruitsCount; i++) {
        if (fruits[i].active &&
            fruits[i].pos.x == nextHead.x &&
            fruits[i].pos.y == nextHead.y) {
            fruits[i].active = false;        // desaparece y NO respawnea
            return fruits[i].growth;
        }
    }
    return 0;
}

static bool AllFruitsCleared(Fruit *fruits, int n) {
    for (int i = 0; i < n; i++) if (fruits[i].active) return false;
    return true;
}

// ------------------------------------------------------------
// JUEGO PRINCIPAL
// ------------------------------------------------------------
int main(void) {
    InitWindow(GRID_WIDTH * TILE_SIZE, GRID_HEIGHT * TILE_SIZE, "Snakebird - Escape Hole");
    SetTargetFPS(60);
    srand((unsigned int)time(NULL));

    GameState state = PLAYING;

    // Snakebird (verde)
    Snakebird snake = {0};
    snake.length = 3;
    snake.body[0].pos = (Vector2){5, 5};
    snake.body[1].pos = (Vector2){5, 6};
    snake.body[2].pos = (Vector2){5, 7};

    // Plataformas: más bloques para escalar
    Platform platforms[8];
    int p = 0;
    // piso
    platforms[p++].rect = (Rectangle){0, GRID_HEIGHT * TILE_SIZE - 40, GRID_WIDTH * TILE_SIZE, 40};
    // “escaleras” a la derecha
    platforms[p++].rect = (Rectangle){520, GRID_HEIGHT * TILE_SIZE - 160, 200, 40};
    platforms[p++].rect = (Rectangle){440, GRID_HEIGHT * TILE_SIZE - 240, 160, 40};
    platforms[p++].rect = (Rectangle){360, GRID_HEIGHT * TILE_SIZE - 320, 160, 40};
    // plataformas a la izquierda-media
    platforms[p++].rect = (Rectangle){80,  GRID_HEIGHT * TILE_SIZE - 200, 200, 40};
    platforms[p++].rect = (Rectangle){60,  GRID_HEIGHT * TILE_SIZE - 320, 120, 40};
    // plataforma central pequeña
    platforms[p++].rect = (Rectangle){320, GRID_HEIGHT * TILE_SIZE - 440, 120, 40};
    // repisa superior
    platforms[p++].rect = (Rectangle){0, 0, GRID_WIDTH * TILE_SIZE, 40}; // techo (solo visual/colisión superior)
    int platformCount = p;

    // Frutas (3 normales + 1 especial)
    Fruit fruits[FRUIT_COUNT];
    for (int i = 0; i < FRUIT_COUNT - 1; i++) {
        fruits[i].pos = RandomFreeCell(&snake, platforms, platformCount);
        fruits[i].active = true;
        fruits[i].growth = 1;
        fruits[i].color  = YELLOW;
    }
    // fruta especial morada (+3)
    fruits[FRUIT_COUNT - 1].pos = RandomFreeCell(&snake, platforms, platformCount);
    fruits[FRUIT_COUNT - 1].active = true;
    fruits[FRUIT_COUNT - 1].growth = 3;
    fruits[FRUIT_COUNT - 1].color  = (Color){170, 80, 255, 255};

    // Agujero de salida (aparece cuando no quedan frutas)
    Goal goal = {0};
    goal.visible = false;
    goal.cell = (Vector2){GRID_WIDTH - 2, GRID_HEIGHT - 2}; // cerca esquina inferior derecha

    float gravityTimer = 0.0f, moveTimer = 0.0f;
    const float gravityDelay = 0.25f;
    const float moveDelay = 0.10f;

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();
        moveTimer   += dt;
        gravityTimer += dt;

        if (state == PLAYING) {
            // Mostrar agujero si ya no quedan frutas
            if (!goal.visible && AllFruitsCleared(fruits, FRUIT_COUNT)) goal.visible = true;

            // -----------------------------
            // INPUT (paso a paso)
            // -----------------------------
            if (moveTimer >= moveDelay) {
                Vector2 dir = (Vector2){0, 0};
                bool wantMove = false;

                if (IsKeyDown(KEY_RIGHT) || IsKeyPressed(KEY_RIGHT)) { dir = (Vector2){ 1,  0}; wantMove = true; }
                else if (IsKeyDown(KEY_LEFT) || IsKeyPressed(KEY_LEFT))  { dir = (Vector2){-1,  0}; wantMove = true; }
                else if (IsKeyDown(KEY_UP) || IsKeyPressed(KEY_UP))      { dir = (Vector2){ 0, -1}; wantMove = true; }
                else if (IsKeyDown(KEY_DOWN) || IsKeyPressed(KEY_DOWN))  { dir = (Vector2){ 0,  1}; wantMove = true; }

                if (wantMove) {
                    Vector2 nextHead = Vector2Add(snake.body[0].pos, dir);

                    // límites
                    if (CellInsideGrid(nextHead) &&
                        !CheckCollisionWithPlatforms(nextHead, platforms, platformCount)) {

                        // “no volar”: si intentas subir y después del movimiento no hay ningún apoyo, cancelamos
                        if (dir.y == -1 && !WouldHaveSupportAfterMove(&snake, dir, platforms, platformCount)) {
                            // bloqueado: subir “al aire” no permitido
                        } else {
                            // ¿vas a comer?
                            int growthIfEat = 0;
                            bool excludeTail = true; // por defecto sí puede ocupar celda de la cola
                            // comprobar colisión con cuerpo (considerando si crecerá)
                            growthIfEat = EatFruitIfAny(nextHead, fruits, FRUIT_COUNT);
                            if (growthIfEat > 0) {
                                // como ya la "comimos" arriba, si al final no nos movemos sería raro;
                                // pero nos vamos a mover salvo choque. Excluir cola sólo si no crece.
                                excludeTail = false;
                            } else {
                                excludeTail = true;
                            }

                            // Checa colisión con cuerpo (nota: si growthIfEat==0 se puede entrar a la cola)
                            bool bodyHit = CheckCollisionWithBody(nextHead, &snake, excludeTail);

                            if (!bodyHit) {
                                // mover cuerpo
                                Vector2 lastTail = snake.body[snake.length - 1].pos;
                                for (int i = snake.length - 1; i > 0; i--) {
                                    snake.body[i].pos = snake.body[i - 1].pos;
                                }
                                snake.body[0].pos = nextHead;

                                // aplicar crecimiento si comió
                                if (growthIfEat > 0) {
                                    for (int g = 0; g < growthIfEat && snake.length < MAX_BODY; g++) {
                                        snake.body[snake.length].pos = lastTail;
                                        snake.length++;
                                    }
                                }

                                moveTimer = 0.0f;

                                // ¿Entró al agujero y es visible?
                                if (goal.visible &&
                                    (int)snake.body[0].pos.x == (int)goal.cell.x &&
                                    (int)snake.body[0].pos.y == (int)goal.cell.y) {
                                    state = WON;
                                }
                            } else {
                                // si no se movió realmente, y habíamos marcado una fruta, revertirla
                                if (growthIfEat > 0) {
                                    // reactivar la fruta en esa celda
                                    for (int i = 0; i < FRUIT_COUNT; i++) {
                                        if (!fruits[i].active &&
                                            Vector2Equals(fruits[i].pos, nextHead)) {
                                            fruits[i].active = true;
                                            break;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // -----------------------------
            // GRAVEDAD
            // -----------------------------
            if (gravityTimer >= gravityDelay) {
                gravityTimer = 0.0f;
                if (!HasSupport(&snake, platforms, platformCount)) {
                    // caer una celda si no hay colisión
                    bool canFall = true;
                    for (int i = 0; i < snake.length; i++) {
                        Vector2 down = (Vector2){ snake.body[i].pos.x, snake.body[i].pos.y + 1 };
                        if (!CellInsideGrid(down) || CheckCollisionWithPlatforms(down, platforms, platformCount)) {
                            canFall = false; break;
                        }
                    }
                    if (canFall) for (int i = 0; i < snake.length; i++) snake.body[i].pos.y += 1;
                }
            }
        }

        // -----------------------------
        // DIBUJO
        // -----------------------------
        BeginDrawing();

        // Fondo: gradiente vertical
        DrawRectangleGradientV(0, 0, GRID_WIDTH * TILE_SIZE, GRID_HEIGHT * TILE_SIZE,
                               (Color){20, 30, 60, 255},   // azul marino
                               (Color){90, 130, 200, 255});// azul claro
        // cuadrícula sutil
        for (int y = 0; y < GRID_HEIGHT; y++) {
            for (int x = 0; x < GRID_WIDTH; x++) {
                DrawRectangleLines(x * TILE_SIZE, y * TILE_SIZE, TILE_SIZE, TILE_SIZE,
                                   (Color){255,255,255,25});
            }
        }

        // plataformas
        for (int i = 0; i < platformCount; i++) {
            DrawRectangleRec(platforms[i].rect, (Color){60, 180, 75, 255});
            DrawRectangleLinesEx(platforms[i].rect, 2, (Color){40, 140, 55, 255});
        }

        // frutas (no respawnean)
        for (int i = 0; i < FRUIT_COUNT; i++) {
            if (fruits[i].active) {
                DrawCircle(fruits[i].pos.x * TILE_SIZE + TILE_SIZE / 2,
                           fruits[i].pos.y * TILE_SIZE + TILE_SIZE / 2,
                           TILE_SIZE / 4, fruits[i].color);
                DrawCircleLines(fruits[i].pos.x * TILE_SIZE + TILE_SIZE / 2,
                                fruits[i].pos.y * TILE_SIZE + TILE_SIZE / 2,
                                TILE_SIZE / 4 + 3, (Color){255,255,255,60});
            }
        }

        // agujero de salida
        if (goal.visible) {
            int cx = (int)goal.cell.x * TILE_SIZE + TILE_SIZE/2;
            int cy = (int)goal.cell.y * TILE_SIZE + TILE_SIZE/2;
            DrawCircle(cx, cy, TILE_SIZE * 0.35f, (Color){20, 20, 20, 255});    // círculo negro
            DrawCircleLines(cx, cy, TILE_SIZE * 0.40f, (Color){220, 220, 220, 80});
        }

        // snakebird (verde)
        for (int i = snake.length - 1; i >= 0; i--) {
            Color c = (i == 0) ? (Color){40, 200, 120, 255} : (Color){95, 230, 160, 255};
            DrawRectangleV((Vector2){snake.body[i].pos.x * TILE_SIZE, snake.body[i].pos.y * TILE_SIZE},
                           (Vector2){TILE_SIZE, TILE_SIZE}, c);
            DrawRectangleLines(snake.body[i].pos.x * TILE_SIZE, snake.body[i].pos.y * TILE_SIZE,
                               TILE_SIZE, TILE_SIZE, (Color){20, 100, 70, 120});
        }

        // UI simple
        DrawText("Come todas las frutas para abrir el agujero y escapar", 10, 10, 18, WHITE);

        if (state == WON) {
            DrawRectangle(0, 0, GRID_WIDTH*TILE_SIZE, GRID_HEIGHT*TILE_SIZE, (Color){0,0,0,140});
            DrawText("¡Escapaste!", GRID_WIDTH*TILE_SIZE/2 - MeasureText("¡Escapaste!", 40)/2,
                     GRID_HEIGHT*TILE_SIZE/2 - 30, 40, RAYWHITE);
            DrawText("Pulsa R para reiniciar", GRID_WIDTH*TILE_SIZE/2 - MeasureText("Pulsa R para reiniciar", 20)/2,
                     GRID_HEIGHT*TILE_SIZE/2 + 20, 20, RAYWHITE);

            if (IsKeyPressed(KEY_R)) {
                // reinicio rápido
                state = PLAYING;
                snake.length = 3;
                snake.body[0].pos = (Vector2){5, 5};
                snake.body[1].pos = (Vector2){5, 6};
                snake.body[2].pos = (Vector2){5, 7};

                for (int i = 0; i < FRUIT_COUNT - 1; i++) {
                    fruits[i].pos = RandomFreeCell(&snake, platforms, platformCount);
                    fruits[i].active = true;
                    fruits[i].growth = 1;
                    fruits[i].color  = YELLOW;
                }
                fruits[FRUIT_COUNT - 1].pos = RandomFreeCell(&snake, platforms, platformCount);
                fruits[FRUIT_COUNT - 1].active = true;
                fruits[FRUIT_COUNT - 1].growth = 3;
                fruits[FRUIT_COUNT - 1].color  = (Color){170, 80, 255, 255};

                goal.visible = false;
                moveTimer = gravityTimer = 0.0f;
            }
        }

        EndDrawing();
    }

    CloseWindow();
    return 0;
}