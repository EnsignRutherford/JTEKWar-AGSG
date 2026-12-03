#ifndef JFTEKWAR_AGSG_INPUT_H
#define JFTEKWAR_AGSG_INPUT_H

int agsg_input_init(void);
void agsg_input_uninit(void);
void agsg_input_pump(void);
void agsg_input_handle_sdl_button(int button, int pressed);
void agsg_input_set_main_menu_visible(int visible);
int agsg_input_home_exit_requested(void);
int agsg_input_take_home_exit(void);
int agsg_input_exit_requested(void);
int agsg_input_dpad_turn_direction(void);

#endif
