#ifndef NCONFIG_RECYCLE_H
#define NCONFIG_RECYCLE_H

#include "files.h"
#include "../../common/ui.h"

void recycle_page(UiCanvas *canvas);
/* NULL opens the bin. Refresh My Documents after restoring the screen on change. */
bool recycle_tools(const char *path);

#endif
