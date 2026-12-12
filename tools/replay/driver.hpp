// One request per line; write only observable values, never pointers.
int main() {
    std::string op;
    while (std::cin >> op) {
        int a, b, c, d;
        if (op == "seed") {
            uint32 seed;
            if (!(std::cin >> seed)) return 2;
            RandSetSeed_Internal(draws, seed);
            continue;
        } else if (op == "register") {
            std::string key;
            if (!(std::cin >> a >> b >> key)) return 2;
            if (a == 27) {
                uint8 bytes[8];
                for (int i = 0; i < 8; ++i)
                    bytes[i] = std::stoul(key.substr(i * 2, 2), nullptr, 16);
                globals.tStringToSNOMapHash[a].entries[SNOFilenameHash(bytes).value] = b;
            } else if (a == 1) {
                globals.tStringToSNOMap[a].entries[SNOFilename(key.c_str()).value] = b;
            } else return 2;
            continue;
        } else if (op == "rng") {
            std::cout << RandGetDWord(draws);
        } else if (op == "difficulty") {
            if (!(std::cin >> a >> b >> c >> d) || c < 0 || c >= HC_NUM_HANDICAP_LEVELS) return 2;
            std::cout << PlayerCanPlayHandicap(a, b, c, d);
        } else if (op == "loot") {
            if (!(std::cin >> a >> b >> c >> d) || b < 0) return 2;
            actor = {{a, b, c}};
            now = d;
            Player player{0};
            std::cout << LootGetCatchupLootTreasureClass(&player);
        } else if (op == "sno") {
            std::string name;
            if (!(std::cin >> a >> name) || (a != 27 && a != 1)) return 2;
            std::cout << SNOFileLookupGUID(a, name.c_str());
        } else return 2;
        std::cout << " " << draws.dwSeed << " " << draws.dwCarry << "\n";
    }
    return 0;
}
