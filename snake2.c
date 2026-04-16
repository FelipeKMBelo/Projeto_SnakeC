#include <stdio.h>
#include <stdlib.h>
#include <conio.h>
#include <windows.h>
#include <time.h>

#define WIDTH        52
#define HEIGHT       32
#define TOP_OFFSET   2
#define SPEED_BASE   150
#define FRUIT_COUNT  5
#define PANEL_X      (WIDTH + 2)
#define PANEL_W      22
#define TABLE_SIZE   (WIDTH * HEIGHT)
#define HS_FILE      "snake_hs.dat"
#define BONUS_TTL    80
#define BONUS_PTS    200
#define BONUS_SPAWN  150
#define MAX_OBSTACLES 20

/* ================= ESTRUTURAS ================= */

typedef struct Node {
    int x, y;
    struct Node *next, *prev;
} Node;

typedef struct {
    int x, y, type;
} Fruit;

typedef struct {
    int x, y;
    int active, ttl, blink;
} BonusFruit;

typedef struct {
    int         pts;
    const char *sym;
    const char *nome;
    int         color;
} FruitInfo;

typedef struct {
    int x, y;
} Obstacle;

/* ================= OPCOES DE COR DA COBRA ================= */

typedef struct {
    const char *nome;
    int head_color;
    int body_color;
} SnakeColorOption;

SnakeColorOption snakeColors[] = {
    { "Verde       ", 10,  2 },
    { "Ciano       ", 11,  3 },
    { "Amarelo     ", 14,  6 },
    { "Vermelho    ", 12,  4 },
    { "Roxo        ", 13,  5 },
    { "Branco      ", 15,  7 },
    { "Azul        ",  9,  1 },
    { "Laranja     ",  6, 14 },
};
#define COLOR_COUNT 8

int snakeColorIdx = 0;

/* ================= GLOBAIS ================= */

Node      *head = NULL;
Node      *tail = NULL;
Fruit      fruits[FRUIT_COUNT];
BonusFruit bonus;
Obstacle   obstacles[MAX_OBSTACLES];
int        obstacleCount = 0;

int occupancyHash[TABLE_SIZE];

int dirX      = 0;
int dirY      = 0;
int score     = 0;
int gameOver  = 0;
int gameTime  = 0;
int level     = 1;
int gameSpeed = SPEED_BASE;
int stepCount = 0;
int highScore = 0;

/*
 * Timer sem thread:
 * A cada passo do loop, acumulamos o tempo gasto (gameSpeed ms).
 * Quando o acumulado atinge 1000 ms, incrementamos gameTime em 1 segundo.
 */
int timerAccum = 0;

HANDLE hConsole;

FruitInfo fruitTable[] = {
    { 10, "@", "Maca     ", 12 },
    { 20, "$", "Banana   ", 14 },
    { 30, "%", "Uva      ",  5 },
    { 50, "&", "Morango  ",  4 },
    {100, "*", "Melancia ",  2 },
};

/* ================= HIGHSCORE ================= */

void load_highscore() {
    FILE *f = fopen(HS_FILE, "rb");
    if (f) { fread(&highScore, sizeof(int), 1, f); fclose(f); }
}

void save_highscore() {
    FILE *f;
    if (score > highScore) highScore = score;
    f = fopen(HS_FILE, "wb");
    if (f) { fwrite(&highScore, sizeof(int), 1, f); fclose(f); }
}

/* ================= UTIL ================= */

void setColor(int color) {
    SetConsoleTextAttribute(hConsole, color);
}

void gotoxy(int x, int y) {
    COORD coord;
    coord.X = (SHORT)x;
    coord.Y = (SHORT)y;
    SetConsoleCursorPosition(hConsole, coord);
}

void hideCursor() {
    CONSOLE_CURSOR_INFO ci;
    ci.dwSize   = 1;
    ci.bVisible = FALSE;
    SetConsoleCursorInfo(hConsole, &ci);
}

void showCursor() {
    CONSOLE_CURSOR_INFO ci;
    ci.dwSize   = 25;
    ci.bVisible = TRUE;
    SetConsoleCursorInfo(hConsole, &ci);
}

/* ================= SNAKE ================= */

int get_hash_index(int x, int y) {
    return y * WIDTH + x;
}

void insert_head(int x, int y) {
    Node *n = (Node *)malloc(sizeof(Node));
    if (!n) { gameOver = 1; return; }
    n->x = x; n->y = y;
    n->next = head; n->prev = NULL;
    if (head) head->prev = n;
    head = n;
    if (!tail) tail = n;
    occupancyHash[get_hash_index(x, y)] = 1;
}

void remove_tail() {
    Node *tmp;
    if (!tail) return;
    occupancyHash[get_hash_index(tail->x, tail->y)] = 0;
    tmp = tail;
    if (tail->prev) { tail = tail->prev; tail->next = NULL; }
    else            { head = tail = NULL; }
    gotoxy(tmp->x, tmp->y); printf(" ");
    free(tmp);
}

void free_snake() {
    Node *cur = head, *nxt;
    while (cur) { nxt = cur->next; free(cur); cur = nxt; }
    head = tail = NULL;
}

void draw_head(int x, int y) {
    setColor(snakeColors[snakeColorIdx].head_color);
    gotoxy(x, y); printf("O");
    setColor(7);
}

void draw_body(int x, int y) {
    setColor(snakeColors[snakeColorIdx].body_color);
    gotoxy(x, y); printf("o");
    setColor(7);
}

/* ================= COLISAO ================= */

int collision_wall(int x, int y) {
    return (x <= 0 || x >= WIDTH - 1 || y <= TOP_OFFSET || y >= HEIGHT - 1);
}

int fruit_at(int x, int y) {
    int i;
    for (i = 0; i < FRUIT_COUNT; i++)
        if (fruits[i].x == x && fruits[i].y == y) return i;
    return -1;
}

/* ================= OBSTACULOS ================= */

int calc_obstacle_count() {
    int n = 3 + (level - 1) * 2;
    if (n > MAX_OBSTACLES) n = MAX_OBSTACLES;
    return n;
}

int near_center(int x, int y) {
    int cx = WIDTH / 2, cy = HEIGHT / 2;
    int dx = x - cx, dy = y - cy;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    return (dx <= 4 && dy <= 3);
}

int pos_has_fruit(int x, int y) {
    int i;
    for (i = 0; i < FRUIT_COUNT; i++)
        if (fruits[i].x == x && fruits[i].y == y) return 1;
    return 0;
}

void generate_obstacles() {
    int i, x, y, valid, tries;
    obstacleCount = calc_obstacle_count();

    for (i = 0; i < obstacleCount; i++) {
        tries = 0;
        do {
            valid = 1;
            x = rand() % (WIDTH  - 2) + 1;
            y = rand() % (HEIGHT - TOP_OFFSET - 2) + TOP_OFFSET + 1;
            if (occupancyHash[get_hash_index(x, y)]) valid = 0;
            if (near_center(x, y))   valid = 0;
            if (pos_has_fruit(x, y)) valid = 0;
            tries++;
        } while (!valid && tries < 500);

        if (!valid) { obstacleCount = i; break; }

        obstacles[i].x = x;
        obstacles[i].y = y;
        occupancyHash[get_hash_index(x, y)] = 2;

        setColor(8);
        gotoxy(x, y); printf("X");
        setColor(7);
    }
}

void clear_obstacles() {
    int i;
    for (i = 0; i < obstacleCount; i++) {
        occupancyHash[get_hash_index(obstacles[i].x, obstacles[i].y)] = 0;
        gotoxy(obstacles[i].x, obstacles[i].y); printf(" ");
    }
    obstacleCount = 0;
}

/* ================= NIVEL ================= */

void update_level() {
    int newLevel = 1 + score / 100;
    if (newLevel > level) {
        level = newLevel;
        gameSpeed = SPEED_BASE - (level - 1) * 10;
        if (gameSpeed < 50) gameSpeed = 50;
        clear_obstacles();
        generate_obstacles();
    }
}

/* ================= TIMER SEM THREAD ================= */

/*
 * Chamada uma vez por passo do loop principal.
 * Soma gameSpeed ao acumulador; a cada 1000 ms completos,
 * incrementa gameTime em 1 segundo e atualiza o painel.
 */
void tick_timer() {
    timerAccum += gameSpeed;
    if (timerAccum >= 1000) {
        timerAccum -= 1000;
        gameTime++;
    }
}

/* ================= FRUTA BONUS ================= */

void draw_bonus(int visible) {
    gotoxy(bonus.x, bonus.y);
    if (visible) { setColor(13); printf("!"); }
    else           printf(" ");
    setColor(7);
}

void spawn_bonus() {
    int x, y, valid, tries = 0, i;
    do {
        valid = 1;
        x = rand() % (WIDTH - 2) + 1;
        y = rand() % (HEIGHT - TOP_OFFSET - 2) + TOP_OFFSET + 1;
        if (occupancyHash[get_hash_index(x, y)]) valid = 0;
        for (i = 0; i < FRUIT_COUNT; i++)
            if (fruits[i].x == x && fruits[i].y == y) { valid = 0; break; }
        tries++;
    } while (!valid && tries < 200);
    if (!valid) return;
    bonus.x = x; bonus.y = y;
    bonus.active = 1; bonus.ttl = BONUS_TTL; bonus.blink = 0;
    draw_bonus(1);
}

void update_bonus() {
    if (!bonus.active) {
        stepCount++;
        if (stepCount >= BONUS_SPAWN) { stepCount = 0; spawn_bonus(); }
        return;
    }
    bonus.ttl--;
    bonus.blink++;
    if (bonus.ttl <= 20) draw_bonus(bonus.blink % 2);
    if (bonus.ttl <= 0)  { draw_bonus(0); bonus.active = 0; }
}

/* ================= CAMPO ================= */

void draw_border() {
    int i;
    setColor(9);
    for (i = 0; i < WIDTH; i++) {
        gotoxy(i, TOP_OFFSET); printf("#");
        gotoxy(i, HEIGHT - 1); printf("#");
    }
    for (i = TOP_OFFSET; i < HEIGHT; i++) {
        gotoxy(0, i); printf("#");
        gotoxy(WIDTH - 1, i); printf("#");
    }
    setColor(7);
}

void generate_fruit(int index) {
    int x, y, valid, i;
    do {
        valid = 1;
        x = rand() % (WIDTH - 2) + 1;
        y = rand() % (HEIGHT - TOP_OFFSET - 2) + TOP_OFFSET + 1;
        if (occupancyHash[get_hash_index(x, y)]) valid = 0;
        for (i = 0; i < FRUIT_COUNT; i++)
            if (i != index && fruits[i].x == x && fruits[i].y == y) { valid = 0; break; }
    } while (!valid);
    fruits[index].x    = x;
    fruits[index].y    = y;
    fruits[index].type = rand() % 5;
    setColor(fruitTable[fruits[index].type].color);
    gotoxy(x, y); printf("%s", fruitTable[fruits[index].type].sym);
    setColor(7);
}

/* ================= PAINEL ================= */

void draw_panel_border() {
    int i, row;
    setColor(8);
    for (row = TOP_OFFSET; row < HEIGHT; row++) {
        gotoxy(PANEL_X, row);               printf("|");
        gotoxy(PANEL_X + PANEL_W - 1, row); printf("|");
    }
    gotoxy(PANEL_X, TOP_OFFSET);
    for (i = 0; i < PANEL_W; i++) printf("-");
    gotoxy(PANEL_X, HEIGHT - 1);
    for (i = 0; i < PANEL_W; i++) printf("-");
    setColor(7);
}

void draw_panel_static() {
    int i;
    draw_panel_border();

    setColor(11);
    gotoxy(PANEL_X + 4, TOP_OFFSET + 1);  printf("=== PAINEL ===");

    setColor(8);
    gotoxy(PANEL_X + 1, TOP_OFFSET + 2);
    for (i = 0; i < PANEL_W - 2; i++) printf("-");

    setColor(7);
    gotoxy(PANEL_X + 2, TOP_OFFSET + 3);  printf("Pontuacao:");
    gotoxy(PANEL_X + 2, TOP_OFFSET + 5);  printf("Tempo:    ");
    gotoxy(PANEL_X + 2, TOP_OFFSET + 6);  printf("Tamanho:  ");
    gotoxy(PANEL_X + 2, TOP_OFFSET + 7);  printf("Nivel:    ");
    gotoxy(PANEL_X + 2, TOP_OFFSET + 8);  printf("Record:   ");
    gotoxy(PANEL_X + 2, TOP_OFFSET + 9);  printf("Obstac.:  ");

    setColor(snakeColors[snakeColorIdx].head_color);
    gotoxy(PANEL_X + 2, TOP_OFFSET + 10); printf("Cobra: O");
    setColor(snakeColors[snakeColorIdx].body_color);
    printf("oo");
    setColor(7);

    setColor(8);
    gotoxy(PANEL_X + 1, TOP_OFFSET + 11);
    for (i = 0; i < PANEL_W - 2; i++) printf("-");

    setColor(11);
    gotoxy(PANEL_X + 3, TOP_OFFSET + 12); printf("FRUTAS   PTS");

    setColor(8);
    gotoxy(PANEL_X + 1, TOP_OFFSET + 13);
    for (i = 0; i < PANEL_W - 2; i++) printf("-");

    for (i = 0; i < 5; i++) {
        gotoxy(PANEL_X + 2, TOP_OFFSET + 14 + i);
        setColor(fruitTable[i].color);
        printf(" %s %s %3d", fruitTable[i].sym, fruitTable[i].nome, fruitTable[i].pts);
    }

    setColor(13);
    gotoxy(PANEL_X + 2, TOP_OFFSET + 19); printf(" ! Bonus        200");

    setColor(8);
    gotoxy(PANEL_X + 1, TOP_OFFSET + 21);
    for (i = 0; i < PANEL_W - 2; i++) printf("-");

    setColor(7);
    gotoxy(PANEL_X + 2, TOP_OFFSET + 22); printf("WASD ou setas");
    gotoxy(PANEL_X + 2, TOP_OFFSET + 23); printf("ESC = pausar");
}

void update_panel() {
    int snakeLen = 0;
    Node *cur = head;
    while (cur) { snakeLen++; cur = cur->next; }

    setColor(10);
    gotoxy(PANEL_X + 2,  TOP_OFFSET + 4);  printf("%-10d", score);

    setColor(14);
    gotoxy(PANEL_X + 12, TOP_OFFSET + 5);  printf("%02d:%02d", gameTime / 60, gameTime % 60);

    setColor(11);
    gotoxy(PANEL_X + 12, TOP_OFFSET + 6);  printf("%-4d", snakeLen);

    setColor(level >= 5 ? 12 : (level >= 3 ? 14 : 10));
    gotoxy(PANEL_X + 12, TOP_OFFSET + 7);  printf("%-4d", level);

    setColor(13);
    gotoxy(PANEL_X + 12, TOP_OFFSET + 8);  printf("%-6d", highScore > score ? highScore : score);

    setColor(8);
    gotoxy(PANEL_X + 12, TOP_OFFSET + 9);  printf("%-4d", obstacleCount);

    setColor(7);
}

/* ================= UPDATE ================= */

void update() {
    int newX, newY, fruitIndex, ateFruit, ateBonus, hval;

    if (dirX == 0 && dirY == 0) return;

    newX = head->x + dirX;
    newY = head->y + dirY;

    if (collision_wall(newX, newY)) { gameOver = 1; return; }

    fruitIndex = fruit_at(newX, newY);
    ateFruit   = (fruitIndex != -1);
    ateBonus   = (bonus.active && bonus.x == newX && bonus.y == newY);

    if (!ateFruit && !ateBonus) {
        hval = occupancyHash[get_hash_index(newX, newY)];
        if (hval == 2) { gameOver = 1; return; }
        if (hval == 1) {
            if (!(tail && newX == tail->x && newY == tail->y)) {
                gameOver = 1; return;
            }
        }
    }

    draw_body(head->x, head->y);
    insert_head(newX, newY);
    draw_head(newX, newY);

    if (ateBonus) {
        score += BONUS_PTS;
        bonus.active = 0;
        stepCount = 0;
    } else if (ateFruit) {
        score += fruitTable[fruits[fruitIndex].type].pts;
        generate_fruit(fruitIndex);
    } else {
        remove_tail();
    }

    update_level();
    update_bonus();
    tick_timer();    /* atualiza o tempo sem precisar de thread */
    update_panel();
}

/* ================= INPUT ================= */

void handle_input(int *paused) {
    int key;
    if (!_kbhit()) return;
    key = _getch();

    if (key == 27) {
        *paused = !(*paused);
        gotoxy(WIDTH / 2 - 4, HEIGHT / 2);
        if (*paused) { setColor(14); printf("PAUSADO "); }
        else         { setColor(0);  printf("        "); }
        setColor(7);
        return;
    }
    if (*paused) return;

    if (key == 0 || key == 224) {
        key = _getch();
        switch (key) {
            case 75: if (dirX !=  1) { dirX = -1; dirY =  0; } break;
            case 77: if (dirX != -1) { dirX =  1; dirY =  0; } break;
            case 72: if (dirY !=  1) { dirX =  0; dirY = -1; } break;
            case 80: if (dirY != -1) { dirX =  0; dirY =  1; } break;
        }
    } else {
        switch (key) {
            case 'a': case 'A': if (dirX !=  1) { dirX = -1; dirY =  0; } break;
            case 'd': case 'D': if (dirX != -1) { dirX =  1; dirY =  0; } break;
            case 'w': case 'W': if (dirY !=  1) { dirX =  0; dirY = -1; } break;
            case 's': case 'S': if (dirY != -1) { dirX =  0; dirY =  1; } break;
        }
    }
}

/* ================= TELA DE COR DA COBRA ================= */

void draw_color_menu() {
    int i, cx = 18;
    system("cls");

    setColor(11);
    gotoxy(cx - 6, 3); printf("========================");
    gotoxy(cx - 6, 4); printf("  Escolha a cor da cobra");
    gotoxy(cx - 6, 5); printf("========================");

    setColor(7);
    gotoxy(cx - 6, 7); printf("  Use W/S ou setas para navegar");
    gotoxy(cx - 6, 8); printf("  ENTER para confirmar");

    for (i = 0; i < COLOR_COUNT; i++) {
        if (i == snakeColorIdx) {
            setColor(15);
            gotoxy(cx - 6, 10 + i); printf(" > ");
        } else {
            setColor(8);
            gotoxy(cx - 6, 10 + i); printf("   ");
        }
        setColor(snakeColors[i].head_color); printf("O");
        setColor(snakeColors[i].body_color); printf("oo ");
        setColor(i == snakeColorIdx ? 15 : 7);
        printf("%s", snakeColors[i].nome);
    }

    setColor(7);
    gotoxy(cx - 6, 10 + COLOR_COUNT + 1);
    printf("  [B] Voltar ao menu");
}

int color_menu() {
    int key;
    draw_color_menu();
    while (1) {
        if (_kbhit()) {
            key = _getch();
            if (key == 0 || key == 224) {
                key = _getch();
                if (key == 72 && snakeColorIdx > 0)               { snakeColorIdx--; draw_color_menu(); }
                if (key == 80 && snakeColorIdx < COLOR_COUNT - 1) { snakeColorIdx++; draw_color_menu(); }
            } else {
                if ((key == 'w' || key == 'W') && snakeColorIdx > 0)               { snakeColorIdx--; draw_color_menu(); }
                if ((key == 's' || key == 'S') && snakeColorIdx < COLOR_COUNT - 1) { snakeColorIdx++; draw_color_menu(); }
                if (key == '\r' || key == '\n') return 1;
                if (key == 'b'  || key == 'B')  return 0;
            }
        }
        Sleep(30);
    }
}

/* ================= MENU PRINCIPAL ================= */

void draw_menu() {
    int i, cx = 20;
    system("cls");

    setColor(10);
    gotoxy(cx - 8, 3); printf("######################");
    gotoxy(cx - 8, 4); printf("#                    #");
    gotoxy(cx - 8, 5); printf("#   S N A K E        #");
    gotoxy(cx - 8, 6); printf("#                    #");
    gotoxy(cx - 8, 7); printf("#       by           #");
    gotoxy(cx - 8, 8); printf("#           Felipe   #");
    gotoxy(cx - 8, 9); printf("######################");

    setColor(14);
    gotoxy(cx - 10, 10); printf("  Frutas e pontuacoes:");
    for (i = 0; i < 5; i++) {
        gotoxy(cx - 8, 12 + i);
        setColor(fruitTable[i].color);
        printf("  [%s] %-10s %3d pts", fruitTable[i].sym, fruitTable[i].nome, fruitTable[i].pts);
    }
    setColor(13);
    gotoxy(cx - 8, 17); printf("  [!] Bonus (tempo)  200 pts");

    setColor(9);
    gotoxy(cx - 10, 19); printf("  WASD ou setas = mover");
    gotoxy(cx - 10, 20); printf("  ESC           = pausar");
    gotoxy(cx - 10, 21); printf("  X = obstaculo (mata)");

    setColor(13);
    gotoxy(cx - 10, 22); printf("  Record: %d", highScore);

    gotoxy(cx - 10, 23);
    setColor(7); printf("  Cobra: ");
    setColor(snakeColors[snakeColorIdx].head_color); printf("O");
    setColor(snakeColors[snakeColorIdx].body_color);  printf("oo");
    setColor(7); printf(" (%s)", snakeColors[snakeColorIdx].nome);

    setColor(11);
    gotoxy(cx - 8, 25); printf("  [1] Jogar");
    setColor(14);
    gotoxy(cx - 8, 26); printf("  [2] Cor da cobra");
    setColor(12);
    gotoxy(cx - 8, 27); printf("  [3] Sair");

    setColor(7);
    gotoxy(cx - 8, 29); printf("  Escolha: ");
}

int menu() {
    int c;
    draw_menu();
    while (1) {
        if (_kbhit()) {
            c = _getch();
            if (c == '1') return 1;
            if (c == '2') { color_menu(); draw_menu(); }
            if (c == '3') return 0;
        }
        Sleep(50);
    }
}

/* ================= GAME OVER ================= */

int game_over_screen() {
    int novoRecord = (score > highScore);
    int bx = WIDTH / 2 - 15;
    int by = HEIGHT / 2 - 6;
    int c;

    save_highscore();

    setColor(12);
    gotoxy(bx, by);      printf(" +------------------------------+ ");
    gotoxy(bx, by +  1); printf(" |                              | ");
    gotoxy(bx, by +  2); printf(" |         GAME  OVER           | ");
    gotoxy(bx, by +  3); printf(" |                              | ");

    setColor(14);
    gotoxy(bx, by +  4); printf(" |  Pontuacao : %-14d  | ", score);
    gotoxy(bx, by +  5); printf(" |  Tempo     : %02d:%02d            | ", gameTime / 60, gameTime % 60);
    gotoxy(bx, by +  6); printf(" |  Nivel     : %-14d  | ", level);

    if (novoRecord) {
        setColor(13);
        gotoxy(bx, by +  7); printf(" |    ** NOVO RECORDE! **       | ");
    } else {
        setColor(8);
        gotoxy(bx, by +  7); printf(" |  Record    : %-14d  | ", highScore);
    }

    setColor(12);
    gotoxy(bx, by +  8); printf(" |                              | ");
    setColor(10);
    gotoxy(bx, by +  9); printf(" |  [R] Reiniciar               | ");
    setColor(11);
    gotoxy(bx, by + 10); printf(" |  [M] Menu principal          | ");
    setColor(9);
    gotoxy(bx, by + 11); printf(" |  [Q] Sair                    | ");
    setColor(12);
    gotoxy(bx, by + 12); printf(" +------------------------------+ ");
    setColor(7);

    while (1) {
        if (_kbhit()) {
            c = _getch();
            if (c == 'r' || c == 'R') return 2;
            if (c == 'm' || c == 'M') return 1;
            if (c == 'q' || c == 'Q') return 0;
        }
        Sleep(50);
    }
}

/* ================= RESET ================= */

void reset_game() {
    int i;
    for (i = 0; i < TABLE_SIZE; i++) occupancyHash[i] = 0;
    free_snake();
    bonus.active = 0; bonus.ttl = 0; bonus.blink = 0;
    stepCount = 0;
    obstacleCount = 0;
    timerAccum = 0;
    dirX = 0; dirY = 0;
    score = 0; gameOver = 0; gameTime = 0;
    level = 1; gameSpeed = SPEED_BASE;
}

/* ================= MAIN ================= */

int main() {
    int i, running = 1, choice, paused;

    hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
    srand((unsigned int)time(NULL));
    hideCursor();
    load_highscore();

    while (running) {
        if (!menu()) {
            showCursor();
            system("cls");
            printf("Ate a proxima!\n");
            return 0;
        }

        reset_game();
        system("cls");
        draw_border();
        draw_panel_static();

        insert_head(WIDTH / 2, HEIGHT / 2);
        draw_head(WIDTH / 2, HEIGHT / 2);

        for (i = 0; i < FRUIT_COUNT; i++)
            generate_fruit(i);

        generate_obstacles();
        update_panel();

        paused = 0;
        while (!gameOver) {
            handle_input(&paused);
            if (!paused) update();
            Sleep(gameSpeed);
        }

        choice = game_over_screen();
        if (choice == 0) running = 0;
    }

    showCursor();
    system("cls");
    printf("Ate a proxima! Record: %d\n", highScore);
    return 0;
}
