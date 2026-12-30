#pragma once

#include <foobar2000/SDK/foobar2000.h>

// What can be a favourite. Also the index into every per-kind table.
enum class Kind { song, album };
constexpr Kind all_kinds[] = {Kind::song, Kind::album};
constexpr size_t kind_count = 2;

// The main menu commands for the playing track. The toolbar buttons run these same commands.
extern const GUID playing_command_guids[kind_count];

struct PlayingState {
    bool playing = false;
    bool favourite[kind_count] = {};
    bool operator==(const PlayingState&) const = default;
};
const PlayingState& playing_state();

// Told when playing_state() changes, whoever changed it: this component, the phone, or a hand
// edit of the playlist. Main thread only, like everything here.
class PlayingStateListener {
public:
    virtual void on_playing_state_changed() = 0;

protected:
    ~PlayingStateListener() = default;
};
void add_listener(PlayingStateListener*);
void remove_listener(PlayingStateListener*);
