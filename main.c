#include <SDL2/SDL.h>
#include <SDL2/SDL_events.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_video.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <math.h>      /* FIX: floor()/ceil() were used without this header */
#include <time.h>
#include <argp.h>
#include <unistd.h>

const char* argp_program_version = "SPer v0.2";
const char* argp_program_bug_address = "<m410y@proton.me>";
static char documentation[] =
    "Simple minesweeper.\n\n"
    "In-game keys:\n"
    "  Left click   open a tile (first click is always safe)\n"
    "  Right click  cycle flag / question; on a number it 'chords'\n"
    "  R  restart    C  change settings    P  print game stats\n"
    "  M  mines left H  help               Esc  quit";

#define supAt(i, j) supField[(i + 1) * (fieldWidth + 2) + (j + 1)]
#define at(i, j) minefield[(i) * fieldWidth + (j)]
#define max(a, b) (((a) > (b)) ? (a) : (b))
#define min(a, b) (((a) < (b)) ? (a) : (b))

#define SIZE 32
#define MINE 9
#define STEP 10

#define NEWGAME 0
#define GAME 1
#define LOST 2
#define WIN 3

struct Arguments
{
    int fieldWidth;
    int fieldHeight;
    int maxMines;
    float safeRadius;   /* FIX: was int, so a fractional safe radius was truncated */
};

static struct argp_option programOptions[] = {
    {"width",  'w', "NUM",   0, "Minefield width (default 8)"},
    {"height", 'h', "NUM",   0, "Minefield height (default 8)"},
    {"mines",  'm', "NUM",   0, "Total mines on minefield (default 10)"},
    {"safe",   's', "DIST",  0, "Minimal distance to mines from start point (default 2)"},
    {"level",  'l', "NAME",  0, "Preset: beginner | intermediate | expert"},
    {0}
};

/* NEW: difficulty presets selectable with --level */
static void applyLevel(struct Arguments* a, const char* name)
{
    if (strcasecmp(name, "beginner") == 0)      { a->fieldWidth = 9;  a->fieldHeight = 9;  a->maxMines = 10; }
    else if (strcasecmp(name, "intermediate") == 0) { a->fieldWidth = 16; a->fieldHeight = 16; a->maxMines = 40; }
    else if (strcasecmp(name, "expert") == 0)   { a->fieldWidth = 30; a->fieldHeight = 16; a->maxMines = 99; }
    else fprintf(stderr, "Unknown level '%s' (use beginner|intermediate|expert)\n", name);
}

static error_t parseOptions(int key, char* arg, struct argp_state *state)
{
    struct Arguments* arguments = state->input;
    switch (key)
    {
    /* FIX: every option guards against a NULL arg (an optional option with no
       value passed atoi(NULL), which crashes). */
    case 'w': if (arg) arguments->fieldWidth  = atoi(arg); break;
    case 'h': if (arg) arguments->fieldHeight = atoi(arg); break;
    case 'm': if (arg) arguments->maxMines    = atoi(arg); break;
    case 's': if (arg) arguments->safeRadius  = atof(arg); break;
    case 'l': if (arg) applyLevel(arguments, arg);          break;
    }
    return 0;
}

static struct argp parser = {
    .options = programOptions,
    .parser = parseOptions,
    .doc = documentation,
    .args_doc = NULL,
};

static struct Arguments arguments = {
    .fieldHeight = 8,
    .fieldWidth = 8,
    .maxMines = 10,
    .safeRadius = 2.0f,
};

static bool running;
static int gameState;
static char *minefield;
static int remaindMines;
static int foundMines;
static int coveredSafe;          /* NEW: how many safe tiles are still hidden */
static struct timespec startTime;
static double finalElapsed;      /* NEW: frozen time once a game ends */
static bool clockRunning;        /* NEW */

static int fieldWidth;
static int fieldHeight;
static int maxMines;
static float safeRadius;

static int width;
static int height;
static SDL_Window* window;

void rightclick(int i, int j);
void leftclick(int i, int j);

static double elapsedSeconds(void)
{
    if (!clockRunning) return finalElapsed;
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    return (now.tv_sec - startTime.tv_sec) + (now.tv_nsec - startTime.tv_nsec) * 1e-9;
}

/* NEW: live HUD in the window title bar (mines left, timer, status). */
static void updateTitle(void)
{
    if (!window) return;
    char buf[160];
    const char* status =
        gameState == WIN  ? "  -  You won!"  :
        gameState == LOST ? "  -  You lost!" : "";
    int t = (gameState == NEWGAME) ? 0 : (int)elapsedSeconds();
    snprintf(buf, sizeof buf, "SPer   Mines: %d   Time: %ds%s",
             remaindMines, t, status);
    SDL_SetWindowTitle(window, buf);
}

void generateField(int restrictI, int restrictJ)
{
    char *supField = malloc((fieldHeight + 2) * (fieldWidth + 2));
    memset(supField, 0, (fieldHeight + 2)*(fieldWidth + 2));

    int safeTiles = 0;
    for (int i = max(0, (int)floor(restrictI - safeRadius)); i <= min(fieldHeight - 1, (int)ceil(restrictI + safeRadius)); ++i)
        for (int j = max(0, (int)floor(restrictJ - safeRadius)); j <= min(fieldWidth - 1, (int)ceil(restrictJ + safeRadius)); ++j)
        {
            if ((i - restrictI) * (i - restrictI) + (j - restrictJ) * (j - restrictJ) <= safeRadius * safeRadius)
            {
                supAt(i, j) += MINE;
                ++safeTiles;
            }
        }

    if (fieldHeight * fieldWidth - safeTiles < maxMines)
    {
        maxMines = fieldWidth * fieldHeight - safeTiles;
        printf("Number of mines was adjusted to fit in safe area.\n");
        for (int i = 0; i < fieldHeight; ++i)
            for (int j = 0; j < fieldWidth; ++j)
            {
                if (supAt(i, j) >= MINE)
                    continue;
                supAt(i, j) += MINE;
                ++supAt(i - 1, j - 1);
                ++supAt(i - 1, j + 0);
                ++supAt(i - 1, j + 1);
                ++supAt(i + 0, j - 1);
                ++supAt(i + 0, j + 1);
                ++supAt(i + 1, j - 1);
                ++supAt(i + 1, j + 0);
                ++supAt(i + 1, j + 1);
            }
    }
    else
    {
        for (int planted = 0; planted < maxMines; ++planted)
        {
            int i, j;
            do
            {
                i = rand() % fieldHeight;
                j = rand() % fieldWidth;
            } while (supAt(i, j) >= MINE);
            supAt(i, j) += MINE;
            ++supAt(i - 1, j - 1);
            ++supAt(i - 1, j + 0);
            ++supAt(i - 1, j + 1);
            ++supAt(i + 0, j - 1);
            ++supAt(i + 0, j + 1);
            ++supAt(i + 1, j - 1);
            ++supAt(i + 1, j + 0);
            ++supAt(i + 1, j + 1);
        }
    }

    for (int i = max(0, (int)floor(restrictI - safeRadius)); i <= min(fieldHeight - 1, (int)ceil(restrictI + safeRadius)); ++i)
        for (int j = max(0, (int)floor(restrictJ - safeRadius)); j <= min(fieldWidth - 1, (int)ceil(restrictJ + safeRadius)); ++j)
        {
            if ((i - restrictI) * (i - restrictI) + (j - restrictJ) * (j - restrictJ) <= safeRadius * safeRadius)
                supAt(i, j) -= MINE;
        }

    for (int i = 0; i < fieldHeight; ++i)
        for (int j = 0; j < fieldWidth; ++j)
        {
            if (supAt(i, j) > MINE) supAt(i, j) = MINE;
            at(i, j) = supAt(i, j) + STEP;
        }
    free(supField);

    coveredSafe = fieldWidth * fieldHeight - maxMines;  /* NEW */
}

void openTile(int i, int j)
{
    if (at(i, j) <= MINE || 19 <= at(i, j))
        return;
    at(i, j) -= STEP;
    --coveredSafe;                  /* NEW: a safe tile was revealed */
    if (at(i, j) != 0)
        return;
    if (i > 0 && at(i - 1, j)) openTile(i - 1, j);
    if (i < fieldHeight - 1 && at(i + 1, j)) openTile(i + 1, j);
    if (j > 0 && at(i, j - 1)) openTile(i, j - 1);
    if (j < fieldWidth - 1 && at(i, j + 1)) openTile(i, j + 1);
    if (i > 0 && j > 0 && at(i - 1, j) < MINE && at(i, j - 1) < MINE) openTile(i - 1, j - 1);
    if (i < fieldHeight - 1 && j > 0 && at(i + 1, j) < MINE && at(i, j - 1) < MINE) openTile(i + 1, j - 1);
    if (i > 0 && j < fieldWidth - 1 && at(i - 1, j) < MINE && at(i, j + 1) < MINE) openTile(i - 1, j + 1);
    if (i < fieldHeight - 1 && j < fieldWidth - 1 && at(i + 1, j) < MINE && at(i, j + 1) < MINE) openTile(i + 1, j + 1);
}

void autoOpen(int I, int J)
{
    int freeTiles = 0;
    int minedTiles = 0;
    for (int i = max(0, I - 1); i <= min(I + 1, fieldHeight - 1); ++i)
        for (int j = max(0, J - 1); j <= min(J + 1, fieldWidth - 1); ++j)
        {
            if (i == I && j == J)
                continue;
            if (at(i, j) >= 3 * STEP)
                return;
            else if (at(i, j) >= 2 * STEP)
                ++minedTiles;
            else if (at(i, j) >= STEP)
                ++freeTiles;
        }
    for (int i = max(0, I - 1); i <= min(I + 1, fieldHeight - 1); ++i)
        for (int j = max(0, J - 1); j <= min(J + 1, fieldWidth - 1); ++j)
        {
            if (i == I && j == J)
                continue;
            if (STEP <= at(i, j) && at(i, j) < 2 * STEP)
            {
                if (at(I, J) == minedTiles)
                    leftclick(i, j);
                else if (at(I, J) == freeTiles + minedTiles)
                    rightclick(i, j);
            }
        }
}

void printGameParams(void)
{
    float minesDensity = (float)(fieldHeight * fieldWidth) / (float)maxMines;
    printf("Game parameters:\n\tField width: %d\n\tField height: %d\n\tTotal mines: %d\n\tSafe start distance: %f\n\tMine density: %f tiles/mine\n\tElapsed time: %f seconds\n",
           fieldWidth, fieldHeight, maxMines, safeRadius, minesDensity, elapsedSeconds());
}

void startNewGame(void)
{
    gameState = NEWGAME;
    clockRunning = false;
    finalElapsed = 0.0;
    maxMines = arguments.maxMines;
    safeRadius = arguments.safeRadius;
    bool needRealloc = fieldHeight != arguments.fieldHeight || fieldWidth != arguments.fieldWidth;
    if (needRealloc)
    {
        fieldHeight = arguments.fieldHeight;
        fieldWidth = arguments.fieldWidth;
        minefield = realloc(minefield, fieldHeight * fieldWidth);
        width = SIZE * fieldWidth;
        height = SIZE * fieldHeight;
        SDL_SetWindowSize(window, width, height);
    }
    memset(minefield, STEP, fieldWidth * fieldHeight);
    foundMines = 0;
    remaindMines = maxMines;
    coveredSafe = fieldWidth * fieldHeight - maxMines;
}

/* FIX: validate scanf() results so bad input no longer leaves variables
   uninitialised or corrupts the game state. */
void changeArguments(void)
{
    char* line = NULL;
    printf("Which value you want to change? [M/w/h/d]: ");
    if (scanf("%ms", &line) != 1 || !line)
        return;
    int v; float f;
    switch (tolower(line[0]))
    {
    case 'm':
        printf("Enter new mines count (last %d): ", arguments.maxMines);
        if (scanf("%d", &v) == 1 && v > 0) arguments.maxMines = v;
        break;
    case 'w':
        printf("Enter new field width (last %d): ", arguments.fieldWidth);
        if (scanf("%d", &v) == 1 && v > 0) arguments.fieldWidth = v;
        break;
    case 'h':
        printf("Enter new field height (last %d): ", arguments.fieldHeight);
        if (scanf("%d", &v) == 1 && v > 0) arguments.fieldHeight = v;
        break;
    case 'd':
        printf("Enter new mine density (last %f): ", (float)(arguments.fieldHeight * arguments.fieldWidth) / (float)arguments.maxMines);
        if (scanf("%f", &f) == 1 && f > 0.0f)
            arguments.maxMines = (int)(arguments.fieldHeight * arguments.fieldWidth / f);
        break;
    default:
        free(line);
        return;
    }
    free(line);
    printf("Value was updated! Starting new game\n");
    startNewGame();
}

void rightclick(int i, int j)
{
    if (gameState == WIN || gameState == LOST || gameState == NEWGAME)
        return;
    switch (at(i, j) / STEP)
    {
    case 0:
        autoOpen(i, j);
        break;
    case 1:
        if (remaindMines)
        {
            --remaindMines;
            if (at(i, j) % STEP == MINE)
                ++foundMines;
            at(i, j) += STEP;
        }
        else
            at(i, j) += 2 * STEP;
        break;
    case 2:
        ++remaindMines;
        if (at(i, j) % STEP == MINE)
            --foundMines;
        at(i, j) += STEP;
        break;
    case 3:
        at(i, j) -= 2 * STEP;
        break;
    }
}

void leftclick(int i, int j)
{
    if (gameState == WIN || gameState == LOST)
        return;
    if (gameState == NEWGAME)
    {
        generateField(i, j);
        foundMines = 0;
        remaindMines = maxMines;
        openTile(i, j);
        gameState = GAME;
        clock_gettime(CLOCK_REALTIME, &startTime);
        clockRunning = true;            /* NEW */
        return;
    }
    switch (at(i, j) / STEP)
    {
    case 0:
        break;
    case 1:
        if (at(i, j) == MINE + STEP)
        {
            for (int i = 0; i < fieldHeight; ++i)
                for (int j = 0; j < fieldWidth; ++j)
                    if (at(i, j) == MINE + STEP || at(i, j) == MINE + 3 * STEP)
                        at(i, j) = MINE;
            gameState = LOST;
            clockRunning = false;       /* NEW */
            finalElapsed = elapsedSeconds();
            printf("You lost!\n");
        }
        else
            openTile(i, j);
        break;
    case 2:
        ++remaindMines;
        if (at(i, j) % STEP == MINE)
            --foundMines;
        at(i, j) -= STEP;
        break;
    case 3:
        if (remaindMines)
        {
            --remaindMines;
            if (at(i, j) % STEP == MINE)
                ++foundMines;
            at(i, j) -= STEP;
        }
        else
            at(i, j) -= 2 * STEP;
        break;
    }
}

void processKeysym(SDL_Keycode sym)
{
    switch (sym)
    {
    case SDLK_ESCAPE:
        running = false;
        break;
    case SDLK_m:
        printf("%d mine flags remaining\n", remaindMines);
        break;
    case SDLK_c:
        changeArguments();
        break;
    case SDLK_r:
        startNewGame();
        break;
    case SDLK_p:
        printGameParams();
        break;
    case SDLK_h:                         /* NEW: in-game help */
        printf("Keys: [Left] open  [Right] flag/chord  R restart  C settings  P stats  M mines  Esc quit\n");
        break;
    }
}

int main(int argc, char** argv)
{
    argp_parse(&parser, argc, argv, 0, NULL, &arguments);
    srand(time(NULL));

    maxMines = arguments.maxMines;
    safeRadius = arguments.safeRadius;
    fieldWidth = arguments.fieldWidth;
    fieldHeight = arguments.fieldHeight;
    minefield = malloc(fieldWidth * fieldHeight);
    memset(minefield, STEP, fieldHeight * fieldWidth);
    coveredSafe = fieldWidth * fieldHeight - maxMines;
    width = fieldWidth * SIZE;
    height = fieldHeight * SIZE;

    /* FIX: SDL/IMG initialisation and asset loading are now checked so a
       missing library or sprites.png fails cleanly instead of segfaulting. */
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    IMG_Init(IMG_INIT_PNG);

    window = SDL_CreateWindow("SPer", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, width, height, 0);
    if (!window)
    {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_Surface* sprites = IMG_Load("sprites.png");
    if (!sprites)
    {
        fprintf(stderr, "Could not load sprites.png: %s\n"
                        "(run the game from the directory that contains sprites.png)\n",
                IMG_GetError());
        SDL_DestroyWindow(window);
        IMG_Quit();
        SDL_Quit();
        return 1;
    }

    SDL_Rect spriteRects[] = {
        {.x = SIZE*0, .y = SIZE*2, .w = SIZE, .h = SIZE},
        {.x = SIZE*0, .y = SIZE*0, .w = SIZE, .h = SIZE},
        {.x = SIZE*1, .y = SIZE*0, .w = SIZE, .h = SIZE},
        {.x = SIZE*2, .y = SIZE*0, .w = SIZE, .h = SIZE},
        {.x = SIZE*3, .y = SIZE*0, .w = SIZE, .h = SIZE},
        {.x = SIZE*0, .y = SIZE*1, .w = SIZE, .h = SIZE},
        {.x = SIZE*1, .y = SIZE*1, .w = SIZE, .h = SIZE},
        {.x = SIZE*2, .y = SIZE*1, .w = SIZE, .h = SIZE},
        {.x = SIZE*3, .y = SIZE*1, .w = SIZE, .h = SIZE},
        {.x = SIZE*1, .y = SIZE*2, .w = SIZE, .h = SIZE},
        {.x = SIZE*2, .y = SIZE*2, .w = SIZE, .h = SIZE},
        {.x = SIZE*3, .y = SIZE*2, .w = SIZE, .h = SIZE},
        {.x = SIZE*0, .y = SIZE*3, .w = SIZE, .h = SIZE},
        {.x = SIZE*1, .y = SIZE*3, .w = SIZE, .h = SIZE},
        {.x = SIZE*2, .y = SIZE*3, .w = SIZE, .h = SIZE},
        {.x = SIZE*3, .y = SIZE*3, .w = SIZE, .h = SIZE},
    };

    gameState = NEWGAME;
    running = true;
    while (running)
    {
        int mouseI, mouseJ;
        if (SDL_GetMouseFocus() == window)
        {
            int mouseX, mouseY;
            SDL_GetMouseState(&mouseX, &mouseY);
            mouseJ = mouseX / SIZE;
            mouseI = mouseY / SIZE;
        }
        else
        {
            mouseI = -1;
            mouseJ = -1;
        }

        /* FIX: dispatch on event.type before touching any union member, and
           handle SDL_QUIT so the close button always works. */
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            switch (event.type)
            {
            case SDL_QUIT:
                running = false;
                break;
            case SDL_WINDOWEVENT:
                if (event.window.event == SDL_WINDOWEVENT_CLOSE)
                    running = false;
                break;
            case SDL_KEYDOWN:
                processKeysym(event.key.keysym.sym);
                break;
            case SDL_MOUSEBUTTONUP:
                if ( !(0 <= mouseI && mouseI < fieldHeight) || !(0 <= mouseJ && mouseJ < fieldWidth) )
                    break;
                if (event.button.button == SDL_BUTTON_LEFT)
                    leftclick(mouseI, mouseJ);
                else if (event.button.button == SDL_BUTTON_RIGHT)
                    rightclick(mouseI, mouseJ);
                break;
            }
        }

        /* NEW: classic win condition (all safe tiles open) in addition to the
           original "all mines flagged" condition. */
        if (gameState == GAME && (foundMines == maxMines || coveredSafe == 0))
        {
            gameState = WIN;
            clockRunning = false;
            finalElapsed = elapsedSeconds();
            printf("You won!\n");
            printGameParams();
            for (int i = 0; i < fieldHeight; ++i)
                for (int j = 0; j < fieldWidth; ++j)
                    if (at(i, j) % STEP < MINE)
                        at(i, j) %= STEP;
        }

        for (int i = 0; i < fieldHeight; ++i)
            for (int j = 0; j < fieldWidth; ++j)
            {
                SDL_Rect windowRect = {
                    .x = SIZE*j,
                    .y = SIZE*i,
                    .w = SIZE,
                    .h = SIZE,
                };
                int spriteNum = at(i, j);
                switch (spriteNum / STEP)
                {
                case 0:
                    break;
                case 1:
                    spriteNum = 10;
                    break;
                case 2:
                    spriteNum = 12;
                    break;
                case 3:
                    spriteNum = 14;
                    break;
                }
                if (spriteNum > MINE && mouseI == i && mouseJ == j)
                    ++spriteNum;
                SDL_BlitSurface(sprites, &spriteRects[spriteNum], SDL_GetWindowSurface(window), &windowRect);
            }

        updateTitle();                  /* NEW */
        SDL_UpdateWindowSurface(window);
        /* FIX: wake up periodically so the on-screen timer keeps ticking. */
        if (running) SDL_WaitEventTimeout(NULL, 250);
    }

    SDL_FreeSurface(sprites);           /* FIX: leaked sprite surface */
    SDL_DestroyWindow(window);
    IMG_Quit();
    SDL_Quit();
    free(minefield);
    return 0;
}
