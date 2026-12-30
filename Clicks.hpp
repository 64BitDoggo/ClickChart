#pragma once

namespace clicks {
    // Looks for click*/release* files in <config>/clicks, else uses the built-in ones.
    void reload();
    void play(bool down, float volume);
}
