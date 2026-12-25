// State behind edit mode: a working copy of the zones plus mouse geometry.
#pragma once
#include "model.h"

enum Edge { EdgeLeft = 1, EdgeTop = 2, EdgeRight = 4, EdgeBottom = 8 };

struct EditedZone {
    Zone zone;             // rect = where it is shown and edited
    int  original = -1;    // index in the list editing started from, -1 for a new zone
    Pt   moved;            // total distance dragged as a whole (resizing does not count)
    bool rectChanged = false;
    Pt   moveStep;         // when set, the zone moves in multiples of this (keeps its icons on the desktop grid)
};

struct RuleConflict { std::wstring rule; int owner; };

class ZoneEditor {
public:
    explicit ZoneEditor(const std::vector<Zone>& shown);

    std::vector<EditedZone>&       Zones()       { return m_zones; }
    const std::vector<EditedZone>& Zones() const { return m_zones; }

    // Topmost (last drawn) zone under the point, or -1. edges = Edge flags near the border.
    int  HitTest(Pt p, int margin, int* edges = nullptr) const;

    static Box DragCreate(Pt from, Pt to);
    static Box DragResize(const Box& orig, int edges, int dx, int dy, int minSize);

    // The distance a drag of (dx, dy) really moves zone i.
    Pt   SnappedMove(int i, int dx, int dy) const;
    void Move(int i, int dx, int dy);
    void SetRect(int i, const Box& r);
    int  Add(const Zone& z);
    void Remove(int i);
    // Rules from the list that another zone owns.
    std::vector<RuleConflict> Conflicts(int i, const std::vector<std::wstring>& rules) const;
    // Assigns rules to zone i, taking them away from any other zone.
    void SetRules(int i, const std::vector<std::wstring>& rules);

    // saved = list before off-screen correction; untouched zones keep their saved position.
    std::vector<Zone> Result(const std::vector<Zone>& saved) const;

private:
    std::vector<EditedZone> m_zones;
};
