#include <iostream>
#include <string>
#include "waterfish/uci.h"

int main(int argc, char* argv[]) {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    waterfish::UCI uci;

    if (argc > 1) {
        std::string cmd;
        for (int i = 1; i < argc; ++i) {
            if (i > 1) cmd += ' ';
            cmd += argv[i];
        }
        uci.process_command(cmd, true);
        return 0;
    }

    uci.loop();
    return 0;
}
