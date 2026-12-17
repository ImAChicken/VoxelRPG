// MusicPlayer.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "MusicPlayer.h"

auto music::bytesPerSecondFromUrl(const std::string& url) -> int {
    const size_t kb = url.rfind("kb.mp3");
    if (kb == std::string::npos) return 0;
    size_t b = kb;
    while (b > 0 && std::isdigit((unsigned char)url[b - 1])) b--;
    if (b == kb || b == 0 || url[b - 1] != '_') return 0;
    return std::atoi(url.substr(b, kb - b).c_str()) * 125;
}

auto music::Player::loadStations(const char* path) -> bool {
        std::vector<Station> out;
        try {
            toml::table t = toml::parse_file(path);
            if (auto* arr = t["station"].as_array())
                for (auto& e : *arr) {
                    auto* s = e.as_table(); if (!s) continue;
                    Station st;
                    st.name = (*s)["name"].value_or(std::string());
                    st.url = (*s)["url"].value_or(std::string());
                    st.genre = (*s)["genre"].value_or(std::string());
                    if (!st.url.empty()) { if (st.name.empty()) st.name = st.url; out.push_back(st); }
                }
        } catch (const toml::parse_error& e) {
            std::cerr << path << ": " << e.description() << "\n";
            return false;
        }
        stations = out;
        std::cout << "Radio stations: " << stations.size() << " from " << path << "\n";
        return true;
    }

auto music::Player::scanMusic(const char* dir) -> void {
        tracks.clear();
        namespace fs = std::filesystem;
        std::error_code ec;
        if (!fs::exists(dir, ec)) {
            fs::create_directories(dir, ec);
            return;
        }
        for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            std::string ext = it->path().extension().string();
            for (char& c : ext) c = (char)std::tolower((unsigned char)c);
            if (ext == ".mp3" || ext == ".flac" || ext == ".wav") tracks.push_back(it->path().string());
        }
        std::sort(tracks.begin(), tracks.end());
    }

auto music::Player::loadBooks(const char* path) -> bool {
        std::vector<Shelf> sh;
        std::vector<Book> bk;
        try {
            toml::table t = toml::parse_file(path);
            if (auto* arr = t["shelf"].as_array())
                for (auto& e : *arr) if (auto* x = e.as_table()) {
                    Shelf s{ (*x)["id"].value_or(std::string()), (*x)["name"].value_or(std::string()) };
                    if (!s.id.empty()) { if (s.name.empty()) s.name = s.id; sh.push_back(s); }
                }
            if (auto* arr = t["book"].as_array())
                for (auto& e : *arr) if (auto* x = e.as_table()) {
                    Book b;
                    b.shelf = (*x)["shelf"].value_or(std::string());
                    b.title = (*x)["title"].value_or(std::string());
                    b.author = (*x)["author"].value_or(std::string());
                    b.reader = (*x)["reader"].value_or(std::string());
                    b.rss = (*x)["rss"].value_or(std::string());
                    if (b.rss.empty()) continue;
                    if (b.title.empty()) b.title = b.rss;
                    bool known = false;
                    for (const auto& s : sh) known = known || s.id == b.shelf;
                    if (!known) { sh.push_back({ b.shelf.empty() ? "more" : b.shelf, b.shelf.empty() ? "More" : b.shelf }); b.shelf = sh.back().id; }
                    bk.push_back(b);
                }
        } catch (const toml::parse_error& e) {
            std::cerr << path << ": " << e.description() << "\n";
            return false;
        }
        shelves = sh;
        books = bk;
        loadMarks();
        std::cout << "Audiobooks: " << books.size() << " on " << shelves.size() << " shelves from " << path << "\n";
        return true;
    }

auto music::Player::openBookAt(int i) -> void {
        if (i < 0 || i >= (int)books.size()) return;
        if (openBook == i && (load == Load::Ready || load == Load::Loading)) return;
        if (job) job->cancel.cancel();
        openBook = i;
        chapters = Feed();
        loadError.clear();
        load = Load::Loading;
        auto j = std::make_shared<Job>();
        j->url = books[(size_t)i].rss;
        job = j;
        std::thread([j]() {
            std::string why;
            const bool ok = net::fetch(j->url, j->body, why, 8u << 20, &j->cancel);
            std::lock_guard<std::mutex> g(j->m);
            j->ok = ok; j->why = why; j->done = true;
        }).detach();
    }

auto music::Player::playChapter(int c, double at) -> void {
        if (openBook < 0 || load != Load::Ready || c < 0 || c >= (int)chapters.items.size()) return;
        leaveBook();
        nowFeed = chapters;                   // (the book playing keeps its chapters while you browse others)
        source = Source::Book; index = openBook;
        startChapter(c, at);
    }

auto music::Player::saveMarks(const char* path) -> void {
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
        std::ofstream f(path);
        f << "# where you stopped in each audiobook: chapter, seconds, feed\n";
        for (const auto& [rss, m] : marks) f << m.chapter << " " << (long)m.seconds << " " << rss << "\n";
        marksDirty = false;
    }

auto music::Player::loadMarks(const char* path) -> void {
        std::ifstream f(path);
        std::string line;
        while (std::getline(f, line)) {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream ls(line);
            Bookmark m; long sec = 0; std::string rss;
            if (ls >> m.chapter >> sec >> rss) { m.seconds = (double)sec; marks[rss] = m; }
        }
    }

auto music::Player::toggle() -> void {
        if (playing()) { stopPlaying(); return; }
        if (source == Source::Book && index >= 0) {
            const Bookmark* m = mark(index);
            if (!nowFeed.items.empty()) startChapter(m ? std::min(m->chapter, (int)nowFeed.items.size() - 1) : 0, m ? m->seconds : 0.0);
            else { openBookAt(index); resumeWhenLoaded = true; }
        }
        else if (source == Source::Track && index >= 0) playTrack(index);
        else playStation(source == Source::Station && index >= 0 ? index : 0);
    }

auto music::Player::step(int d) -> void {
        if (source == Source::Book) {
            if (!nowFeed.items.empty()) { leaveBook(); startChapter(std::clamp(chapter + d, 0, (int)nowFeed.items.size() - 1), 0.0); }
            return;
        }
        if (source == Source::Track && !tracks.empty()) playTrack(((index + d) % (int)tracks.size() + (int)tracks.size()) % (int)tracks.size());
        else if (!stations.empty()) playStation(((std::max(0, index) + d) % (int)stations.size() + (int)stations.size()) % (int)stations.size());
    }

auto music::Player::update(bool carried, float volume) -> void {
        if (!carried) { if (playing()) stopPlaying(); unpair(); }
        // a song from your folder ended: the next one
        if (source == Source::Track && stream.state() == State::Ended && !tracks.empty()) step(1);
        // a book's chapters arrived
        if (job) {
            std::unique_lock<std::mutex> g(job->m);
            if (job->done) {
                const bool ok = job->ok;
                const std::string body = job->body, why = job->why;
                g.unlock();
                job.reset();
                if (ok) {
                    chapters = parseRss(body);
                    load = chapters.items.empty() ? Load::Failed : Load::Ready;
                    loadError = chapters.items.empty() ? "no chapters in the feed" : std::string();
                } else { load = Load::Failed; loadError = why; }
                if (resumeWhenLoaded && load == Load::Ready) resumeBook();
                resumeWhenLoaded = false;
            }
        }
        // a chapter ended: the next, or the book is done
        if (source == Source::Book && stream.state() == State::Ended) {
            if (chapter + 1 < (int)nowFeed.items.size()) startChapter(chapter + 1, 0.0);
            else { if (index >= 0 && index < (int)books.size()) { marks[books[(size_t)index].rss] = { 0, 0.0 }; marksDirty = true; } stream.stop(); }
        }
        // where you are in the book, kept as it plays (and saved now and then)
        const auto now = std::chrono::steady_clock::now();
        if (source == Source::Book && stream.state() == State::Playing && now - lastMark > std::chrono::seconds(5)) {
            lastMark = now;
            if (index >= 0 && index < (int)books.size()) { marks[books[(size_t)index].rss] = { chapter, stream.position() }; marksDirty = true; }
        }
        if (marksDirty && now - lastSave > std::chrono::seconds(30)) { lastSave = now; saveMarks(); }
        auto feed = stream.feed();
        if (!feed) { if (voice) { sound::gAudio.stop(voice); voice = 0; } bound = 0; return; }
        if (stream.session() != bound || rebind || (voice && !sound::gAudio.playing(voice))) {
            if (voice) sound::gAudio.stop(voice);
            sound::PlayDesc d;
            d.bus = sound::Bus::Music;
            d.inWorld = radio != 0;
            d.pos = radioPos;
            d.gain = volume;
            voice = sound::gAudio.playFeed(feed, d);
            bound = stream.session();
            rebind = false;
        }
        if (voice) { sound::gAudio.setGain(voice, volume * (radio ? 2.0f : 1.0f)); if (radio) sound::gAudio.setPos(voice, radioPos); }
    }

auto music::Player::title() const -> std::string {
        if (source == Source::Book) {
            if (chapter >= 0 && chapter < (int)nowFeed.items.size()) return nowFeed.items[(size_t)chapter].title;
            return {};
        }
        return stream.title();
    }

auto music::Player::status() const -> std::string {
        const State s = stream.state();
        if (s == State::Error) return stream.error();
        if (s == State::Playing) { auto f = stream.feed(); if (f && f->seconds() < 0.05f) return "buffering"; }
        if (source == Source::Book && s == State::Playing) {
            const double len = chapterLength();
            return clockText(stream.position()) + (len > 0.0 ? " / " + clockText(len) : std::string());
        }
        if (source == Source::Book && resumeWhenLoaded) return "fetching the chapters";
        return stateName(s);
    }

auto music::Player::startChapter(int c, double at) -> void {
        if (index < 0 || index >= (int)books.size() || c < 0 || c >= (int)nowFeed.items.size()) return;
        chapter = c;
        const std::string& url = nowFeed.items[(size_t)c].url;
        stream.playUrl(url, at, bytesPerSecondFromUrl(url));
        marks[books[(size_t)index].rss] = { c, at };
        marksDirty = true;
    }

auto music::Player::leaveBook() -> void {
        if (source != Source::Book || index < 0 || index >= (int)books.size()) return;
        const State s = stream.state();
        if (s == State::Playing || s == State::Buffering) {
            marks[books[(size_t)index].rss] = { chapter, stream.position() };
            marksDirty = true;
        }
    }
