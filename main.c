#include "syscalls/syscalls.h"
#include "math/rng.h"
#include "math/math.h"
#include "keyboard_input.h"
#include "input_keycodes.h"

typedef union {
    struct {
        uint8_t neighbors   : 4;
        uint8_t uncovered   : 1;
        uint8_t flag        : 1;
        uint8_t cell_type   : 2;
    };
    uint8_t cell;
} cell;

cell *field;
uint8_t field_w, field_h;

rng_t rng;

#define INDEX(x,y) (((y) * field_w) + (x))

#define FIELD_EMPTY 0
#define FIELD_MINE  1
#define FIELD_KEY   2

#define CELL_SIZE 30

draw_ctx *ctx;

bool reveal = false;

color get_cell_color(cell c){
    if (reveal) {
        if (c.flag) return c.cell_type == FIELD_MINE ? 0xFF00FF00 : 0xFFFF5F00;
        if (c.cell_type == FIELD_MINE) return 0xFFFF0000;
        if (c.cell_type == FIELD_KEY) return 0xFF0000FF;
        return 0xFF000000;
    }
    if (!c.uncovered) return c.flag ? 0xFF0000FF : 0xFF777777;
    switch (c.cell_type) {
        case FIELD_EMPTY: {
            if (!c.neighbors) return 0xFF000000;
            uint8_t col = (9 + c.neighbors & 0xF);
            col = (col << 4) | col;
            return (0xFF << 24) | (col << 16) | (col << 8) | col;
        }
        case FIELD_MINE:
            return 0xFFFF0000;
        case FIELD_KEY:
            return 0xFF00FF00;
        default: return 0xFF777777;
    }
}

color get_neighbor_txt_color(uint8_t n){
    switch (n) {
        case 1: return 0xFF0000FF;
        case 2: return 0xFFFFFF00;
        case 3: return 0xFFFF5F00;
        default: return 0xFFFF0000;
    }
}

char get_char_for_reveal(cell c){
    if (reveal) {
        if (c.flag) return c.cell_type == FIELD_MINE ? 'v' : 'x';
        if (c.cell_type == FIELD_MINE) return 'M';
        if (c.cell_type == FIELD_KEY) return 'K';
        return ' ';
    }
    return ' ';
}

uint8_t flags = 0;

void redraw_map(){
    for (uint8_t x = 0; x < field_w; x++){
        for (uint8_t y = 0; y < field_h; y++){
            uint8_t n = field[INDEX(x,y)].neighbors;
            if (field[INDEX(x, y)].flag) flags++;
            fb_fill_rect(ctx, x * CELL_SIZE, y * CELL_SIZE, CELL_SIZE, CELL_SIZE, get_cell_color(field[INDEX(x,y)]));
            if (n)
                fb_draw_char(ctx, x * CELL_SIZE + (CELL_SIZE/4), y * CELL_SIZE + (CELL_SIZE/4), '0' + n, CELL_SIZE/CHAR_SIZE, get_neighbor_txt_color(n));
            if (reveal)
                fb_draw_char(ctx, x * CELL_SIZE + (CELL_SIZE/4), y * CELL_SIZE + (CELL_SIZE/4), get_char_for_reveal(field[INDEX(x,y)]), CELL_SIZE/CHAR_SIZE, 0xFFFFFFFF);
        }
    }
}

uint16_t cell_at(gpu_point point){
    return (point.x/CELL_SIZE << 8) | point.y/CELL_SIZE;
}

extern void uncover_xy(uint8_t x, uint8_t y);

uint8_t count_neighbors(uint8_t x, uint8_t y){
    uint8_t c = 0;
    for (int8_t nx = -1; nx <= 1; nx++)
        for (int8_t ny = -1; ny <= 1; ny++){
            if ((!nx && !ny) || x+nx < 0 || x+nx >= field_w || y+ny < 0 || y+ny > field_h) continue;
            uint16_t ind = INDEX(x+nx,y+ny);
            if (field[ind].cell_type == FIELD_MINE){ c++; continue; }
        }
    return c;
}

void uncover_xy(uint8_t x, uint8_t y){
    uint16_t index = INDEX(x,y);
    if (field[index].uncovered || field[index].flag) return;
    field[index].uncovered = 1;
    uint8_t n = count_neighbors(x, y);
    field[index].neighbors = min(8,n);
    if (n == 0){
        for (int8_t nx = -1; nx <= 1; nx++)
            for (int8_t ny = -1; ny <= 1; ny++){
                if ((!nx && !ny) || x+nx < 0 || x+nx >= field_w || y+ny < 0 || y+ny > field_h) continue;
                if (!field[INDEX(x+nx,y+ny)].uncovered && !field[INDEX(x+nx,y+ny)].flag) uncover_xy(x+nx, y+ny);
            }
    }
}

void uncover_cell(gpu_point point){
    uint16_t cell_coord = cell_at(point);
    uint8_t x = cell_coord >> 8;
    uint8_t y = cell_coord & 0xFF;
    uncover_xy(x, y);
}

void flag_cell(gpu_point point){
    uint16_t cell_coord = cell_at(point);
    uint8_t x = cell_coord >> 8;
    uint8_t y = cell_coord & 0xFF;
    uint16_t index = INDEX(x,y);
    field[index].flag = !field[index].flag;
}

bool clicked = false;
uint8_t num_mines = 0;
char sdata[256];

int main(int argc, char *argv[]){
    field_w = 16;
    field_h = 16;
    field = malloc(field_w*field_h);
    ctx = malloc(sizeof(draw_ctx));
    ctx->width = 600;
    ctx->height = 600;
    request_draw_ctx(ctx);
    rng_seed(&rng, get_time());
    
    num_mines = rng_next8(&rng) % min(field_w+field_h,32);
    
    
    for (uint8_t i = 0; i < num_mines; i++)
        field[rng_between16(&rng, 0, field_w*field_h)].cell_type = FIELD_MINE;
    
    while (!should_close_ctx()){
        fb_clear(ctx, 0);
        mouse_data data = {};
        get_mouse_status(&data);
        if (mouse_button_down(&data, 0)){
            if (!clicked) uncover_cell(data.position);
            clicked = true;
        } else if (mouse_button_down(&data, 1)){
            if (!clicked) flag_cell(data.position);
            clicked = true;
        } else if (mouse_button_down(&data, 2)){
            if (!clicked && flags == num_mines) reveal = true;
            clicked = true;
        } else {
            clicked = false;
        }
        
        kbd_event event = {};
        if (read_event(&event) && event.type == KEY_PRESS && event.key == KEY_ESC) halt(0);
        
        flags = 0;
        redraw_map();
        string_format_buf(sdata, 256, "%i mine\n%i flags", num_mines,flags);
        fb_draw_string(ctx, sdata, field_w * CELL_SIZE + CELL_SIZE, CELL_SIZE, 2, 0xFFFFFFFF);
        
        commit_draw_ctx(ctx);
    }
}
