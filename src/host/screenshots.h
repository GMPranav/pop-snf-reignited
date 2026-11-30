#pragma once

/* "screenshots/" (or "../screenshots/" when that is what exists), creating it if needed. */
const char *screenshot_dir(void);

/* Saves the current frame as <screenshot_dir>/<name> */
void screenshot_save(const char *name);
