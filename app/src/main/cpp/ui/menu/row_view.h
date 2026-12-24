#pragma once

#include <string>
#include <vector>

#include "ui/menu/row.h"
#include "ui/painter.h"

// Place et dessine chaque genre de ligne. Ajouter un genre : sa fabrique dans row.h, sa place
// et son dessin ici, son effet au toucher dans Host::tapRow().
namespace helix::menu {

// Une ligne et ses zones, en pixels dans la vue.
struct PlacedRow {
    Row row;
    Rect rect;
    Rect control;             // Partie dessinée à droite ou sous le libellé.
    int columns = 1;          // Choix segmenté.
    std::vector<Rect> zones;  // Ce qui se touche : une par case, sinon une seule.
    std::vector<std::string> lines;  // Note, coupée à la largeur de la carte.
    bool divided = false;  // Un filet la sépare de la précédente.

    void shift(Point by);
};

// La carte qui reçoit les lignes.
struct Column {
    float x = 0;
    float w = 0;
    float u = 1;
    float su = 1;
};

// Range les lignes l'une sous l'autre à partir de y = 0.
std::vector<PlacedRow> placeRows(TextEngine& text, const Column& card, std::vector<Row> rows);

// Ce qui change dans une ligne sans venir de la configuration.
struct RowLook {
    int pressed = -1;    // Zone sous le doigt, -1 si aucune.
    bool armed = false;  // Bouton déjà touché une fois, qui attend la confirmation.
    float on = 0;        // Interrupteur, même en mouvement : de 0 à 1.
};

void drawRow(const Painter& p, const PlacedRow& placed, const RowLook& look);

}  // namespace helix::menu
