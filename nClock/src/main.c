#include "app.h"
#include "diagnose.h"

int main(int argc, char **argv) {
#ifdef NCLOCK_DIAGNOSTIC
    int result = app_run(argc, argv);
    clock_diag_finish(result);
    return result;
#else
    return app_run(argc, argv);
#endif
}
