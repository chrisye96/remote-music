// One-click favourites. They are kept in two ordinary playlists, one for songs and one for albums,
// so the phone page reads and writes the same data through beefweb and nothing has to be synced.

#include "favourites.h"

#include <algorithm>
#include <map>
#include <string>
#include <unordered_set>
#include <vector>

DECLARE_COMPONENT_VERSION("Remote Music Favourites", "0.1.0",
    "Favourite the song or album with one click. Favourites are kept in two playlists.\n\n"
    "https://github.com/chrisye96/remote-music");
VALIDATE_COMPONENT_FILENAME("foo_remote_music.dll");

const GUID playing_command_guids[kind_count] = {
    {0x96dac166, 0x1e73, 0x4e80, {0x8d, 0xe8, 0x12, 0xfd, 0x7c, 0xdb, 0x5c, 0x72}},
    {0xc4939e3a, 0xb570, 0x44d3, {0x9b, 0x46, 0xc3, 0x4d, 0xac, 0xf7, 0x23, 0x92}},
};

namespace {

const GUID selection_command_guids[kind_count] = {
    {0xc83fe289, 0x9701, 0x4f43, {0xad, 0x31, 0x2d, 0xb3, 0x19, 0xd0, 0xe4, 0xbf}},
    {0x1c7135bb, 0x04e2, 0x4897, {0xb4, 0xeb, 0x04, 0xb4, 0xeb, 0x06, 0xdc, 0xc2}},
};

size_t index_of(Kind kind) { return static_cast<size_t>(kind); }

// ---------- Texts ----------

// foobar2000 has no language setting, only translated builds, so look at how it names a command
// of its own. Windows itself may well be in another language.
bool is_foobar_chinese()
{
    for (const auto& commands : mainmenu_commands::enumerate())
        for (uint32_t i = 0; i < commands->get_command_count(); ++i)
            if (commands->get_command(i) == standard_commands::guid_main_stop) {
                pfc::string8 name;
                commands->get_name(i, name);
                return pfc::string_find_first(name, "停") != SIZE_MAX;
            }
    return false;
}

struct Text {
    const char* en;
    const char* zh;
    const char* get() const
    {
        static const bool chinese = is_foobar_chinese();
        return chinese ? zh : en;
    }
};

// A playlist is recognised by either name, whatever the language. The phone page
// looks for the same names.
constexpr Text playlist_names[kind_count] = {{"♥ Songs", "♥ 歌曲"}, {"♥ Albums", "♥ 专辑"}};
constexpr Text playing_names[kind_count]
    = {{"Favourite playing song", "收藏正在播放的歌曲"}, {"Favourite playing album", "收藏正在播放的专辑"}};
constexpr Text selection_names[kind_count] = {{"Favourite song", "收藏歌曲"}, {"Favourite album", "收藏专辑"}};
constexpr Text descriptions[kind_count] = {
    {"Adds the song to your favourites, or removes it if it is one.", "加入收藏；已经收藏的会取消收藏。"},
    {"Adds the whole album to your favourites, or removes it if it is one.", "收藏整张专辑；已经收藏的会取消收藏。"},
};
constexpr Text not_an_album_message
    = {"These tracks have no album tag and their folder holds too many tracks to be one album, so nothing was added.",
        "这些歌没有专辑标签，所在文件夹里的歌又太多，不像是一张专辑，所以没有收藏。"};
constexpr Text locked_message = {"The playlist \"%s\" is locked, so it was not changed.", "播放列表“%s”已锁定，没有改动。"};

// ---------- The two playlists ----------

size_t find_playlist(Kind kind)
{
    const auto& names = playlist_names[index_of(kind)];
    const auto api = playlist_manager::get();
    const size_t found = api->find_playlist(names.get());
    return found != SIZE_MAX ? found : api->find_playlist(names.get() == names.en ? names.zh : names.en);
}

metadb_handle_list playlist_tracks(size_t playlist)
{
    metadb_handle_list tracks;
    if (playlist != SIZE_MAX)
        playlist_manager::get()->playlist_get_all_items(playlist, tracks);
    return tracks;
}

// What makes two tracks the same favourite. A song is its exact file and subsong, so tracks of a
// cue sheet or an ISO stay apart. An album is its folder plus album tag, as on the phone page:
// most web tracks have no tags at all, and then the folder is the album.
class Identity {
public:
    explicit Identity(Kind kind)
    {
        if (kind == Kind::album)
            titleformat_compiler::get()->compile_safe(m_album, "$directory_path(%path%)$char(10)%album%");
    }

    // The album tag comes after the line break
    static bool is_untagged_album(const std::string& id) { return id.ends_with("\n") || id.ends_with("\n?"); }

    std::string operator()(const metadb_handle_ptr& track) const
    {
        if (m_album.is_empty())
            return std::string(track->get_path()) + "\n" + std::to_string(track->get_subsong_index());
        pfc::string8 text;
        track->format_title(nullptr, text, m_album, nullptr);
        return text.get_ptr();
    }

private:
    titleformat_object::ptr m_album;
};

using Identities = std::unordered_set<std::string>;

Identities identities_of(const Identity& identity, metadb_handle_list_cref tracks)
{
    Identities result;
    for (const auto& track : tracks)
        result.insert(identity(track));
    return result;
}

bool contains_all(const Identities& all, const Identities& wanted)
{
    return !wanted.empty() && std::ranges::all_of(wanted, [&](const auto& id) { return all.contains(id); });
}

bool are_favourites(Kind kind, metadb_handle_list_cref tracks)
{
    const auto favourites = playlist_tracks(find_playlist(kind));
    if (favourites.get_count() == 0)
        return false;
    const Identity identity(kind);
    return contains_all(identities_of(identity, favourites), identities_of(identity, tracks));
}

std::string raw_folder(const metadb_handle_ptr& track)
{
    const std::string path = track->get_path();
    return path.substr(0, path.find_last_of("/\\") + 1);
}

// Without an album tag the folder is the album, but a folder may also hold thousands of unrelated
// tracks. server.py and app.js have the same number.
constexpr size_t max_untagged_album = 200;

// Every track of the wanted albums, in album order. Each album is taken from the playlist that
// holds most of it: the one being played may only have a single song of it.
metadb_handle_list whole_albums(const Identity& identity, const Identities& wanted, metadb_handle_list_cref seeds)
{
    std::map<std::string, metadb_handle_list> best;
    std::unordered_set<std::string> folders;
    const auto consider = [&](metadb_handle_list_cref tracks, bool any_folder) {
        std::map<std::string, metadb_handle_list> found;
        std::unordered_set<const metadb_handle*> seen;
        for (const auto& track : tracks) {
            // Comparing folders first keeps this quick with tens of thousands of tracks
            if (!any_folder && !folders.contains(raw_folder(track)))
                continue;
            const auto id = identity(track);
            if (wanted.contains(id) && seen.insert(track.get_ptr()).second)
                found[id].add_item(track);
        }
        for (auto& [id, album] : found)
            if (album.get_count() > best[id].get_count())
                best[id] = album;
    };

    for (const auto& track : seeds)
        folders.insert(raw_folder(track));
    consider(seeds, true); // tracks from outside any playlist, such as a library viewer
    const auto api = playlist_manager::get();
    for (size_t i = 0; i < api->get_playlist_count(); ++i)
        consider(playlist_tracks(i), false);

    metadb_handle_list result;
    for (const auto& [id, album] : best)
        if (!Identity::is_untagged_album(id) || album.get_count() <= max_untagged_album)
            result.add_items(album);
    return result;
}

void toggle(Kind kind, metadb_handle_list_cref tracks)
{
    const auto api = playlist_manager::get();
    const Identity identity(kind);
    const auto wanted = identities_of(identity, tracks);
    if (wanted.empty())
        return;

    size_t playlist = find_playlist(kind);
    const auto favourites = playlist_tracks(playlist);
    const auto existing = identities_of(identity, favourites);
    bool done;
    if (contains_all(existing, wanted)) {
        pfc::bit_array_bittable remove(favourites.get_count());
        for (size_t i = 0; i < favourites.get_count(); ++i)
            remove.set(i, wanted.contains(identity(favourites[i])));
        api->playlist_undo_backup(playlist);
        done = api->playlist_remove_items(playlist, remove);
    } else {
        metadb_handle_list add;
        Identities added_songs;
        const Identity song(Kind::song);
        for (const auto& track : kind == Kind::album ? whole_albums(identity, wanted, tracks) : metadb_handle_list(tracks))
            if (!existing.contains(identity(track)) && added_songs.insert(song(track)).second)
                add.add_item(track);
        if (add.get_count() == 0) {
            popup_message::g_show(not_an_album_message.get(), "Remote Music");
            return;
        }
        if (playlist == SIZE_MAX)
            playlist = api->create_playlist(playlist_names[index_of(kind)].get(), SIZE_MAX, SIZE_MAX);
        else
            api->playlist_undo_backup(playlist);
        done = playlist != SIZE_MAX && api->playlist_add_items(playlist, add, pfc::bit_array_false());
    }
    if (!done)
        popup_message::g_show(
            pfc::string_printf(locked_message.get(), playlist_names[index_of(kind)].get()), "Remote Music");
}

// ---------- The state of the playing track ----------

PlayingState g_state;
std::vector<PlayingStateListener*> g_listeners;

metadb_handle_list playing_track()
{
    metadb_handle_list result;
    metadb_handle_ptr track;
    if (playback_control::get()->get_now_playing(track))
        result.add_item(track);
    return result;
}

void set_state(const PlayingState& state)
{
    if (state == g_state)
        return;
    g_state = state;
    const auto listeners = g_listeners; // one may remove itself
    for (auto* listener : listeners)
        listener->on_playing_state_changed();
}

void refresh_state()
{
    PlayingState state;
    const auto track = playing_track();
    state.playing = track.get_count() > 0;
    if (state.playing)
        for (const auto kind : all_kinds)
            state.favourite[index_of(kind)] = are_favourites(kind, track);
    set_state(state);
}

class PlaybackWatcher : public play_callback_static {
public:
    unsigned get_flags() override { return flag_on_playback_new_track | flag_on_playback_stop; }
    void on_playback_new_track(metadb_handle_ptr) override { refresh_state(); }
    void on_playback_stop(play_control::t_stop_reason reason) override
    {
        if (reason != play_control::stop_reason_starting_another)
            set_state({});
    }
    void on_playback_starting(play_control::t_track_command, bool) override {}
    void on_playback_seek(double) override {}
    void on_playback_pause(bool) override {}
    void on_playback_edited(metadb_handle_ptr) override {}
    void on_playback_dynamic_info(const file_info&) override {}
    void on_playback_dynamic_info_track(const file_info&) override {}
    void on_playback_time(double) override {}
    void on_volume_change(float) override {}
};
play_callback_static_factory_t<PlaybackWatcher> g_playback_watcher;

// Sees every change of the two playlists, also those the phone makes
class PlaylistWatcher : public playlist_callback_static {
public:
    unsigned get_flags() override
    {
        return flag_on_items_added | flag_on_items_removed | flag_on_items_replaced | flag_on_playlists_removed
            | flag_on_playlist_renamed;
    }
    void on_items_added(size_t playlist, size_t, metadb_handle_list_cref, const bit_array&) override { changed(playlist); }
    void on_items_removed(size_t playlist, const bit_array&, size_t, size_t) override { changed(playlist); }
    void on_items_replaced(size_t playlist, const bit_array&, const pfc::list_base_const_t<t_on_items_replaced_entry>&) override
    {
        changed(playlist);
    }
    void on_playlists_removed(const bit_array&, size_t, size_t) override { refresh_state(); }
    void on_playlist_renamed(size_t, const char*, size_t) override { refresh_state(); }

    void on_items_reordered(size_t, const size_t*, size_t) override {}
    void on_items_removing(size_t, const bit_array&, size_t, size_t) override {}
    void on_items_selection_change(size_t, const bit_array&, const bit_array&) override {}
    void on_item_focus_change(size_t, size_t, size_t) override {}
    void on_items_modified(size_t, const bit_array&) override {}
    void on_items_modified_fromplayback(size_t, const bit_array&, play_control::t_display_level) override {}
    void on_item_ensure_visible(size_t, size_t) override {}
    void on_playlist_activate(size_t, size_t) override {}
    void on_playlist_created(size_t, const char*, size_t) override {}
    void on_playlists_reorder(const size_t*, size_t) override {}
    void on_playlists_removing(const bit_array&, size_t, size_t) override {}
    void on_default_format_changed() override {}
    void on_playback_order_changed(size_t) override {}
    void on_playlist_locked(size_t, bool) override {}

private:
    static void changed(size_t playlist)
    {
        if (std::ranges::any_of(all_kinds, [&](Kind kind) { return find_playlist(kind) == playlist; }))
            refresh_state();
    }
};
service_factory_single_t<PlaylistWatcher> g_playlist_watcher;

// ---------- Menus ----------

// Playback menu: for the playing track. These can get a keyboard shortcut or a toolbar button.
class PlayingCommands : public mainmenu_commands_v3, private PlayingStateListener {
public:
    uint32_t get_command_count() override { return kind_count; }
    GUID get_command(uint32_t index) override { return playing_command_guids[index]; }
    void get_name(uint32_t index, pfc::string_base& out) override { out = playing_names[index].get(); }
    bool get_description(uint32_t index, pfc::string_base& out) override
    {
        out = descriptions[index].get();
        return true;
    }
    GUID get_parent() override { return mainmenu_groups::playback_etc; }
    bool get_display(uint32_t index, pfc::string_base& text, uint32_t& flags) override
    {
        get_name(index, text);
        flags = !g_state.playing ? flag_disabled : g_state.favourite[index] ? flag_checked : 0;
        return true;
    }
    void execute(uint32_t index, ctx_t) override { toggle(all_kinds[index], playing_track()); }

    uint32_t allowed_check_flags(uint32_t, const GUID&) override { return flag_checked; }
    void add_state_callback(state_callback* callback) override
    {
        if (m_callbacks.empty())
            add_listener(this);
        m_callbacks.push_back(callback);
    }
    void remove_state_callback(state_callback* callback) override
    {
        std::erase(m_callbacks, callback);
        if (m_callbacks.empty())
            remove_listener(this);
    }

private:
    void on_playing_state_changed() override
    {
        const auto callbacks = m_callbacks;
        for (auto* callback : callbacks)
            for (const auto& guid : playing_command_guids)
                callback->menu_state_changed(guid, pfc::guid_null);
    }
    std::vector<state_callback*> m_callbacks;
};
mainmenu_commands_factory_t<PlayingCommands> g_playing_commands;

// Right-click menu: for the selected tracks
class SelectionCommands : public contextmenu_item_simple {
public:
    GUID get_parent() override { return contextmenu_groups::root; }
    unsigned get_num_items() override { return kind_count; }
    GUID get_item_guid(unsigned index) override { return selection_command_guids[index]; }
    void get_item_name(unsigned index, pfc::string_base& out) override { out = selection_names[index].get(); }
    bool get_item_description(unsigned index, pfc::string_base& out) override
    {
        out = descriptions[index].get();
        return true;
    }
    bool context_get_display(unsigned index, metadb_handle_list_cref tracks, pfc::string_base& out, unsigned& flags,
        const GUID&) override
    {
        get_item_name(index, out);
        // No tick for huge selections: working it out would hold up the menu
        if (tracks.get_count() <= 1000 && are_favourites(all_kinds[index], tracks))
            flags |= FLAG_CHECKED;
        return true;
    }
    void context_command(unsigned index, metadb_handle_list_cref tracks, const GUID&) override
    {
        toggle(all_kinds[index], tracks);
    }
};
contextmenu_item_factory_t<SelectionCommands> g_selection_commands;

} // namespace

const PlayingState& playing_state() { return g_state; }
void add_listener(PlayingStateListener* listener) { g_listeners.push_back(listener); }
void remove_listener(PlayingStateListener* listener) { std::erase(g_listeners, listener); }
