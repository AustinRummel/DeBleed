// DeBleed - Audio De-bleeding Application
// A clone of THR Debleeder for drum microphone bleed removal

#include "DeBleedProcessor.h"
#include "DeBleedGUI.h"
#include <iostream>

int main(int argc, char* argv[]) {
    std::cout << "DeBleed - Audio De-bleeding Application" << std::endl;
    std::cout << "Starting..." << std::endl;
    
    try {
        DeBleedGUI gui;
        return gui.run();
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}
