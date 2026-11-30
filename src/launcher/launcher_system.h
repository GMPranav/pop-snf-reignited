#pragma once
/* What the launcher does outside its window: the APK picker, extraction, starting the game and the save file. */

#include <string>

/* Makes the launcher's folder the working directory; app_dir() returns it afterwards. */
void init_app_dir(void);
const std::string &app_dir(void);

/* Windows file picker; empty string if cancelled */
std::string open_apk_dialog(void);

/* Extraction runs on a worker thread; poll it once per frame. */
void start_extraction(const std::string &apk_path);
bool extraction_running(void);
float extraction_progress(void);
std::string extraction_status(void);       /* current step */
const std::string &extraction_result(void); /* outcome of the last run, empty before the first one */
void poll_extraction(void);
void wait_for_extraction(void);

/* Windows display settings of the game executable (compatibility flag and graphics preference) */
void apply_game_display_settings(int gpu_preference);
/* Starts the game and closes the launcher (reports an error if it cannot be started) */
void launch_game(bool debug);

bool has_save_file(void);
std::string save_file_path(void);
std::string save_file_info(void);
bool delete_save_data(void);   /* keeps a .bak copy of the primary save */
