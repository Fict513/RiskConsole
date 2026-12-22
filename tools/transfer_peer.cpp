// Optional Windows interoperability check for mobile/test-core.cjs.
// Link against the same native objects as the Windows app.
#include "../native/transfer.h"
#include <winrt/base.h>
#include <iostream>

int main() try {
    winrt::init_apartment();
    auto boards=loadBoards("build/boards/boards.json");
    auto rules=loadRules("build/boards/rules.json");
    for(std::string line;std::getline(std::cin,line);) {
        auto game=portableLoad(line,boards,rules);
        if(game->winner<0 && !game->apply(game->decide())) return 1;
        std::cout<<portableSave(*game)<<std::endl;
    }
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what();
    return 2;
}
