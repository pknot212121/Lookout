#include <iostream>
#include <string>
#include <thread>
#include <vector>
#include "tile_visitor.h"

int main()
{
    std::vector<std::thread> threads;

    for (int face = 0; face < 6; ++face)
    {
        threads.emplace_back([face]
        {
            std::string output = "face" + std::to_string(face) + ".mbtiles";
            TileVisitor visitor("../Tiles/tiles.mbtiles", output.c_str(), face);
            visitor.visit(0, 0, 0);
            std::cout << "FACE " + std::to_string(face) + " FINISHED\n";
        });
    }

    for (auto& t : threads)
        t.join();
}