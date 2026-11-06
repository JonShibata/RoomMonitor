#include <AppContext.h>

// Composition root: a single AppContext owns all runtime state.
// This is the only global in the program; every manager, sensor, and
// the web server live as members of AppContext.
AppContext app;

void setup() {
    app.setup();
}

void loop() {
    app.loop();
}
