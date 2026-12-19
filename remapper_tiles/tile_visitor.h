#pragma once
#include "defines.h"
#include "converter.h"
#include "tile_reader.h"
#include "tile_writer.h"

class TileVisitor
{
    public:
    TileVisitor(const char* readPath, const char* writePath, int face) : face(face)
    {
        converter = new Converter();
        reader = new TileReader(readPath);
        writer = new TileWriter();
        writer->init(writePath);
    }

    ~TileVisitor()
    {
        delete converter;
        delete reader;
        delete writer;
    }

    void visit(int z, int tx, int ty)
    {
        converter->render(*reader, face, z, tx, ty);
        writer->write(z, tx, ty, converter->write());
        if (z == MAX_ZOOM)
        {
            return;
        }
        visit(z+1, 2*tx, 2*ty);
        visit(z+1, 2*tx, 2*ty+1);
        visit(z+1, 2*tx+1, 2*ty);
        visit(z+1, 2*tx+1, 2*ty+1);
        if (z == 0)
        {
            writer->finish();
        }
    }

    private:

    Converter *converter = nullptr;
    TileReader *reader = nullptr;
    TileWriter *writer = nullptr;
    int face;
};