#include "MidiClip.h"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace composer;

void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

int main()
{
    try
    {
        MidiClip clip;
        Note root, third, fifth;
        third.pitch = 64;
        fifth.pitch = 67;
        const std::vector<Note> chord { root, third, fifth };
        require(clip.addNotes(chord).wasOk(), "Add chord");
        require(clip.notes() == chord, "Retain note values and identities");
        require(clip.undo() && clip.notes().empty(), "Undo whole chord in one step");
        require(clip.redo() && clip.notes() == chord, "Redo whole chord");

        auto moved = chord;
        for (auto& note : moved)
        {
            note.start += 240;
            note.duration = 480;
            note.velocity = 100;
            note.channel = 16;
        }
        require(clip.replaceNotes(moved).wasOk(), "Edit selection");
        require(clip.notes() == moved, "Apply all selected note changes");
        require(clip.undo() && clip.notes() == chord, "Undo selection atomically");

        auto invalid = moved;
        invalid.back().duration = std::numeric_limits<Tick>::max();
        require(clip.replaceNotes(invalid).failed(), "Reject overflowing duration");
        require(clip.notes() == chord, "Failed batch leaves no partial edits");
        require(clip.redo() && clip.notes() == moved, "Failed batch preserves redo");

        require(clip.removeNotes({ root.id, "missing" }).failed(), "Reject partial deletion");
        require(clip.notes() == moved, "Failed deletion retains selection");
        require(clip.removeNotes({ root.id, third.id, fifth.id }).wasOk(), "Delete chord");
        require(clip.notes().empty(), "Delete all notes");
        require(clip.undo() && clip.notes() == moved, "Restore deleted notes and ordering");
        require(clip.addNotes({ root }).failed(), "Reject existing identity");
        Note repeated;
        require(clip.addNotes({ repeated, repeated }).failed(), "Reject duplicate batch identity");
        auto duplicate = moved;
        duplicate.push_back(moved.front());
        require(clip.replaceNotes(duplicate).failed(), "Reject repeated replacement");
        require(clip.removeNotes({ root.id, root.id }).failed(), "Reject repeated deletion");

        MidiClip bounds(960);
        Note edge;
        edge.pitch = 0;
        edge.velocity = 1;
        edge.channel = 1;
        require(bounds.addNotes({ edge }).wasOk(), "Accept lower MIDI bounds and exact clip end");
        edge.pitch = 127;
        edge.velocity = 127;
        edge.channel = 16;
        require(bounds.replaceNotes({ edge }).wasOk(), "Accept upper MIDI bounds");
        for (int kind = 0; kind < 10; ++kind)
        {
            auto bad = edge;
            switch (kind)
            {
                case 0: bad.pitch = -1; break;
                case 1: bad.pitch = 128; break;
                case 2: bad.velocity = 0; break;
                case 3: bad.velocity = 128; break;
                case 4: bad.channel = 0; break;
                case 5: bad.channel = 17; break;
                case 6: bad.start = -1; break;
                case 7: bad.duration = 0; break;
                case 8: bad.start = 960; break;
                case 9: bad.id = {}; break;
            }
            require(bounds.replaceNotes({ bad }).failed(), "Reject invalid MIDI/timing field");
            require(bounds.notes() == std::vector<Note> { edge }, "Invalid edit preserves note");
        }

        require(clip.addNotes({}).wasOk() && clip.replaceNotes({}).wasOk()
                    && clip.removeNotes({}).wasOk(), "Empty operations succeed");
        require(clip.redo() && clip.notes().empty(), "Empty operations preserve redo");
        Note branch;
        require(clip.addNotes({ branch }).wasOk() && !clip.redo(), "New edit invalidates redo");

        require(MidiClip::snap(119, 240) == 0, "Snap below midpoint");
        require(MidiClip::snap(120, 240) == 240, "Snap midpoint forward");
        require(MidiClip::snap(241, 240) == 240, "Snap above grid");
        require(MidiClip::snap(-1, 240) == 0, "Clamp negative time");
        const auto maximum = std::numeric_limits<Tick>::max();
        require(MidiClip::snap(maximum, 240) % 240 == 0, "Snap without integer overflow");
        require(MidiClip::snap(maximum, maximum) == maximum, "Maximum grid");
        bool rejectedGrid = false, rejectedClip = false;
        try { MidiClip::snap(0, 0); } catch (const std::invalid_argument&) { rejectedGrid = true; }
        try { MidiClip invalidClip(0); } catch (const std::invalid_argument&) { rejectedClip = true; }
        require(rejectedGrid && rejectedClip, "Reject invalid grid and clip length");

        std::cout << "PASS: MIDI bounds, batch atomicity, history, snap and overflow\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
