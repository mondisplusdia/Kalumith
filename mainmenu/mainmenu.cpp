#include <ncurses.h>

#include <locale.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <csignal>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <thread>

using std::string;
using std::vector;

static bool g_shell_on_exit = false;
static const int kMenuCount = 9;

struct CmdResult {
    int status;
    string out;
};

struct WifiNetwork {
    string ssid;
    int signal = -1000;
    bool secure = false;
};

static string trim(const string& s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) {
        ++a;
    }
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) {
        --b;
    }
    return s.substr(a, b - a);
}

static bool starts_with(const string& s, const string& prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

static vector<string> split_lines(const string& text) {
    vector<string> lines;
    std::istringstream in(text);
    string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(line);
    }
    return lines;
}

static CmdResult run_cmd(const string& cmd) {
    FILE* fp = popen(cmd.c_str(), "r");
    if (fp == nullptr) {
        return {-1, ""};
    }
    string out;
    char buf[4096];
    while (fgets(buf, sizeof(buf), fp) != nullptr) {
        out += buf;
    }
    int st = pclose(fp);
    int code = -1;
    if (st != -1) {
        if (WIFEXITED(st)) {
            code = WEXITSTATUS(st);
        } else if (WIFSIGNALED(st)) {
            code = 128 + WTERMSIG(st);
        }
    }
    return {code, out};
}

static bool read_file(const string& path, string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        return false;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

static bool write_file(const string& path, const string& data, mode_t mode) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) {
        return false;
    }
    f.write(data.data(), static_cast<std::streamsize>(data.size()));
    f.close();
    if (!f) {
        return false;
    }
    chmod(path.c_str(), mode);
    return true;
}

static bool root_password_set() {
    string shadow;
    if (!read_file("/etc/shadow", shadow)) {
        return false;
    }
    for (const string& line : split_lines(shadow)) {
        if (!starts_with(line, "root:")) {
            continue;
        }
        size_t end = line.find(':', 5);
        if (end == string::npos) {
            return false;
        }
        string hash = line.substr(5, end - 5);
        return !hash.empty() && hash[0] != '!' && hash[0] != '*';
    }
    return false;
}

// Feed the new password to chpasswd through a pipe so it never appears in
// argv or in a shell command line.
static bool set_root_password(const string& password) {
    int fds[2];
    if (pipe(fds) != 0) {
        return false;
    }
    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return false;
    }
    if (pid == 0) {
        if (dup2(fds[0], STDIN_FILENO) < 0) {
            _exit(127);
        }
        close(fds[0]);
        close(fds[1]);
        execl("/usr/sbin/chpasswd", "chpasswd", static_cast<char*>(nullptr));
        _exit(127);
    }

    close(fds[0]);
    string data = "root:" + password + "\n";
    size_t off = 0;
    while (off < data.size()) {
        ssize_t n = write(fds[1], data.data() + off, data.size() - off);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        off += static_cast<size_t>(n);
    }
    close(fds[1]);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            return false;
        }
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        return false;
    }
    return root_password_set();
}

static bool ensure_dir(const string& path) {
    if (mkdir(path.c_str(), 0755) == 0) {
        return true;
    }
    return errno == EEXIST;
}

static string shell_quote(const string& s) {
    string out = "'";
    for (char c : s) {
        if (c == '\'') {
            out += "'\\''";
        } else {
            out.push_back(c);
        }
    }
    out.push_back('\'');
    return out;
}

static string wpa_escape(const string& s) {
    string out;
    for (char c : s) {
        if (c == '\\' || c == '"') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return out;
}

// iw prints non-ASCII and non-printable SSID bytes as C-style escapes, e.g.
// "admin的iPhone" becomes "admin\xe7\x9a\x84iPhone".  wpa_supplicant needs the
// original bytes, so decode iw's representation before writing the config.
static string decode_iw_ssid(const string& s) {
    auto hexval = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        if (s[i] != '\\' || i + 1 >= s.size()) {
            out.push_back(s[i++]);
            continue;
        }
        char n = s[i + 1];
        if (n == 'x' && i + 3 < s.size()) {
            int hi = hexval(s[i + 2]);
            int lo = hexval(s[i + 3]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 4;
                continue;
            }
        }
        switch (n) {
        case '\\': out.push_back('\\'); i += 2; break;
        case '"': out.push_back('"'); i += 2; break;
        case 'n': out.push_back('\n'); i += 2; break;
        case 'r': out.push_back('\r'); i += 2; break;
        case 't': out.push_back('\t'); i += 2; break;
        default: out.push_back(s[i++]); break;
        }
    }
    return out;
}

static string apt_escape(const string& s) {
    string out;
    for (char c : s) {
        if (c == '\\' || c == '"') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return out;
}

static vector<string> dir_entries(const string& path) {
    vector<string> res;
    DIR* d = opendir(path.c_str());
    if (d == nullptr) {
        return res;
    }
    struct dirent* e;
    while ((e = readdir(d)) != nullptr) {
        string name = e->d_name;
        if (name == "." || name == "..") {
            continue;
        }
        res.push_back(name);
    }
    closedir(d);
    std::sort(res.begin(), res.end());
    return res;
}

static bool ignored_wired(const string& name) {
    if (name == "lo") return true;
    if (starts_with(name, "wl")) return true;
    if (starts_with(name, "docker")) return true;
    if (starts_with(name, "veth")) return true;
    if (starts_with(name, "br-")) return true;
    if (starts_with(name, "virbr")) return true;
    if (starts_with(name, "tun")) return true;
    if (starts_with(name, "tap")) return true;
    if (starts_with(name, "sit")) return true;
    if (starts_with(name, "dummy")) return true;
    if (starts_with(name, "wg")) return true;
    return false;
}

static vector<string> wireless_interfaces() {
    vector<string> res;
    CmdResult r = run_cmd("/usr/sbin/iw dev 2>/dev/null");
    for (const string& raw : split_lines(r.out)) {
        string line = trim(raw);
        if (starts_with(line, "Interface ")) {
            string name = trim(line.substr(std::string("Interface ").size()));
            if (!name.empty() && std::find(res.begin(), res.end(), name) == res.end()) {
                res.push_back(name);
            }
        }
    }
    if (res.empty()) {
        for (const string& name : dir_entries("/sys/class/net")) {
            if ((starts_with(name, "wl") || starts_with(name, "mlan")) &&
                std::find(res.begin(), res.end(), name) == res.end()) {
                res.push_back(name);
            }
        }
    }
    return res;
}

static vector<string> wired_interfaces() {
    vector<string> res;
    for (const string& name : dir_entries("/sys/class/net")) {
        if (!ignored_wired(name)) {
            res.push_back(name);
        }
    }
    return res;
}

static string ipv4_of(const string& iface) {
    CmdResult r = run_cmd("/usr/sbin/ip -4 -o addr show dev " + iface + " 2>/dev/null");
    for (const string& raw : split_lines(r.out)) {
        size_t p = raw.find(" inet ");
        if (p == string::npos) {
            continue;
        }
        string rest = raw.substr(p + 6);
        size_t q = rest.find_first_of(" \t");
        return rest.substr(0, q);
    }
    return "";
}

static string local_ipv4_summary() {
    vector<string> addresses;
    for (const string& iface : wireless_interfaces()) {
        string ip = ipv4_of(iface);
        if (!ip.empty()) {
            addresses.push_back(ip + " (" + iface + ")");
        }
    }
    for (const string& iface : wired_interfaces()) {
        string ip = ipv4_of(iface);
        if (!ip.empty()) {
            addresses.push_back(ip + " (" + iface + ")");
        }
    }
    if (addresses.empty()) {
        return "(no IPv4 address)";
    }
    string result;
    for (size_t i = 0; i < addresses.size(); ++i) {
        if (i != 0) {
            result += ", ";
        }
        result += addresses[i];
    }
    return result;
}

static string wifi_ssid_of(const string& iface) {
    CmdResult r = run_cmd("/usr/sbin/iw dev " + iface + " link 2>/dev/null");
    for (const string& raw : split_lines(r.out)) {
        string line = trim(raw);
        if (starts_with(line, "SSID:")) {
            return trim(line.substr(5));
        }
    }
    return "";
}

static string current_proxy() {
    string s;
    if (!read_file("/etc/deployer/proxy.url", s)) {
        return "";
    }
    return trim(s);
}

static bool read_number(const string& path, long long& value) {
    string raw;
    if (!read_file(path, raw)) {
        return false;
    }
    raw = trim(raw);
    if (raw.empty()) {
        return false;
    }
    char* end = nullptr;
    errno = 0;
    long long parsed = std::strtoll(raw.c_str(), &end, 10);
    if (errno != 0 || end == raw.c_str()) {
        return false;
    }
    value = parsed;
    return true;
}

// The kernel's ACPI battery driver reads the Embedded Controller and exposes
// the result through /sys/class/power_supply.  Prefer BAT* so USB/phone
// charging supplies are not mistaken for the laptop battery.
static string battery_summary() {
    string chosen;
    for (const string& name : dir_entries("/sys/class/power_supply")) {
        if (!starts_with(name, "BAT")) {
            continue;
        }
        string type;
        if (!read_file("/sys/class/power_supply/" + name + "/type", type)) {
            continue;
        }
        if (trim(type) != "Battery") {
            continue;
        }
        chosen = name;
        break;
    }
    if (chosen.empty()) {
        return "";
    }
    const string base = "/sys/class/power_supply/" + chosen;
    long long capacity = -1;
    if (!read_number(base + "/capacity", capacity)) {
        long long now = 0;
        long long full = 0;
        if (read_number(base + "/energy_now", now) &&
            read_number(base + "/energy_full", full) && full > 0) {
            capacity = (now * 100 + full / 2) / full;
        } else if (read_number(base + "/charge_now", now) &&
                   read_number(base + "/charge_full", full) && full > 0) {
            capacity = (now * 100 + full / 2) / full;
        }
    }
    if (capacity < 0) {
        return "";
    }
    capacity = std::max<long long>(0, std::min<long long>(100, capacity));
    string status;
    if (read_file(base + "/status", status)) {
        status = trim(status);
    }
    string out = "Battery: " + std::to_string(capacity) + "%";
    if (!status.empty() && status != "Unknown") {
        out += " (" + status + ")";
    }
    return out;
}

static bool apply_proxy(const string& input) {
    string url = trim(input);
    if (!url.empty() && url.find("://") == string::npos) {
        url = "http://" + url;
    }
    if (url.find_first_of(" \t\r\n") != string::npos) {
        return false;
    }
    if (!ensure_dir("/etc/deployer") || !ensure_dir("/etc/apt/apt.conf.d") ||
        !ensure_dir("/etc/profile.d")) {
        return false;
    }
    if (!write_file("/etc/deployer/proxy.url", url.empty() ? string() : url + "\n", 0600)) {
        return false;
    }
    string env = "# generated by mainmenu\n";
    if (url.empty()) {
        env += "unset http_proxy https_proxy HTTP_PROXY HTTPS_PROXY all_proxy ALL_PROXY\n";
        env += "export no_proxy='localhost,127.0.0.1,::1' NO_PROXY='localhost,127.0.0.1,::1'\n";
    } else {
        string q = shell_quote(url);
        env += "export http_proxy=" + q + "\n";
        env += "export https_proxy=" + q + "\n";
        env += "export HTTP_PROXY=" + q + "\n";
        env += "export HTTPS_PROXY=" + q + "\n";
        env += "export all_proxy=" + q + "\n";
        env += "export ALL_PROXY=" + q + "\n";
        env += "export no_proxy='localhost,127.0.0.1,::1'\n";
        env += "export NO_PROXY='localhost,127.0.0.1,::1'\n";
    }
    if (!write_file("/etc/deployer/proxy.env", env, 0600)) {
        return false;
    }
    string profile =
        "if [ -r /etc/deployer/proxy.env ]; then\n"
        "    . /etc/deployer/proxy.env\n"
        "fi\n";
    if (!write_file("/etc/profile.d/99-deployer-proxy.sh", profile, 0644)) {
        return false;
    }
    const string apt_path = "/etc/apt/apt.conf.d/99proxy";
    if (url.empty()) {
        unlink(apt_path.c_str());
    } else {
        string aq = apt_escape(url);
        string apt = "Acquire::http::Proxy \"" + aq + "\";\n"
                     "Acquire::https::Proxy \"" + aq + "\";\n";
        if (!write_file(apt_path, apt, 0644)) {
            return false;
        }
    }
    return true;
}

static bool write_wifi_config(const string& iface, const string& ssid,
                              const string& password, bool secure) {
    if (!ensure_dir("/etc/wpa_supplicant")) {
        return false;
    }
    string cfg = "country=CN\n\nnetwork={\n";
    cfg += "    ssid=\"" + wpa_escape(ssid) + "\"\n";
    if (secure) {
        cfg += "    key_mgmt=WPA-PSK\n";
        cfg += "    psk=\"" + wpa_escape(password) + "\"\n";
    } else {
        cfg += "    key_mgmt=NONE\n";
    }
    cfg += "}\n";
    if (!write_file("/etc/wpa_supplicant/wpa_supplicant.conf", cfg, 0600)) {
        return false;
    }
    if (!write_file("/run/wpa_supplicant-interface", iface + "\n", 0600)) {
        return false;
    }
    return true;
}

static vector<WifiNetwork> parse_scan(const string& text) {
    vector<WifiNetwork> blocks;
    WifiNetwork cur;
    bool in_bss = false;
    auto flush = [&]() {
        if (in_bss && !cur.ssid.empty()) {
            blocks.push_back(cur);
        }
    };
    for (const string& raw : split_lines(text)) {
        string line = trim(raw);
        if (starts_with(line, "BSS ")) {
            flush();
            cur = WifiNetwork();
            in_bss = true;
            continue;
        }
        if (!in_bss) {
            continue;
        }
        if (starts_with(line, "SSID:")) {
            cur.ssid = decode_iw_ssid(trim(line.substr(5)));
        } else if (starts_with(line, "signal:")) {
            string rest = trim(line.substr(7));
            char* end = nullptr;
            double v = std::strtod(rest.c_str(), &end);
            if (end != rest.c_str()) {
                cur.signal = static_cast<int>(v);
            }
        } else if (starts_with(line, "capability:")) {
            if (line.find("Privacy") != string::npos) {
                cur.secure = true;
            }
        } else if (starts_with(line, "RSN:") || starts_with(line, "WPA:")) {
            cur.secure = true;
        }
    }
    flush();

    std::map<string, WifiNetwork> best;
    for (const WifiNetwork& n : blocks) {
        auto it = best.find(n.ssid);
        if (it == best.end() || n.signal > it->second.signal) {
            best[n.ssid] = n;
        }
    }
    vector<WifiNetwork> res;
    res.reserve(best.size());
    for (const auto& kv : best) {
        res.push_back(kv.second);
    }
    std::sort(res.begin(), res.end(),
              [](const WifiNetwork& a, const WifiNetwork& b) { return a.signal > b.signal; });
    return res;
}

static vector<WifiNetwork> scan_wifi(const string& iface, string& diag) {
    run_cmd("/usr/sbin/rfkill unblock wifi 2>/dev/null");
    run_cmd("/usr/sbin/ip link set dev " + iface + " up 2>/dev/null");
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    CmdResult r = run_cmd("/usr/sbin/iw dev " + iface + " scan 2>&1");
    diag = r.out;
    return parse_scan(r.out);
}

static void message_box(const string& title, const string& text) {
    erase();
    attrset(A_BOLD);
    mvaddnstr(0, 1, title.c_str(), COLS - 2);
    attrset(A_NORMAL);
    mvhline(1, 1, '-', COLS - 2);
    int y = 3;
    for (const string& line : split_lines(text)) {
        if (y >= LINES - 2) {
            break;
        }
        mvaddnstr(y++, 2, line.c_str(), COLS - 4);
    }
    mvaddnstr(LINES - 2, 2, "Press any key...", COLS - 4);
    refresh();
    getch();
}

static bool confirm_box(const string& title, const string& text) {
    erase();
    attrset(A_BOLD);
    mvaddnstr(0, 1, title.c_str(), COLS - 2);
    attrset(A_NORMAL);
    mvhline(1, 1, '-', COLS - 2);
    int y = 3;
    for (const string& line : split_lines(text)) {
        if (y >= LINES - 2) {
            break;
        }
        mvaddnstr(y++, 2, line.c_str(), COLS - 4);
    }
    mvaddnstr(LINES - 2, 2, "Press y to confirm, any other key to cancel", COLS - 4);
    refresh();
    int ch = getch();
    return ch == 'y' || ch == 'Y';
}

static int select_menu(const string& title, const vector<string>& header,
                       const vector<string>& items, const string& hint,
                       bool allow_rescan = false) {
    if (items.empty()) {
        return -1;
    }
    int idx = 0;
    int top = 0;
    while (true) {
        erase();
        attrset(A_BOLD);
        mvaddnstr(0, 1, title.c_str(), COLS - 2);
        attrset(A_NORMAL);
        int y = 2;
        for (const string& line : header) {
            if (y >= LINES - 4) {
                break;
            }
            mvaddnstr(y++, 1, line.c_str(), COLS - 3);
        }
        if (!header.empty()) {
            ++y;
        }
        int avail = LINES - y - 3;
        if (avail < 1) {
            avail = 1;
        }
        if (idx < top) {
            top = idx;
        }
        if (idx >= top + avail) {
            top = idx - avail + 1;
        }
        for (int i = top; i < static_cast<int>(items.size()) && i < top + avail; ++i) {
            if (i == idx) {
                attron(A_REVERSE);
            }
            mvaddnstr(y + (i - top), 2, items[i].c_str(), COLS - 4);
            if (i == idx) {
                attroff(A_REVERSE);
            }
        }
        if (static_cast<int>(items.size()) > avail) {
            mvprintw(y + avail, 2, "-- %d/%d --", idx + 1, static_cast<int>(items.size()));
        }
        mvaddnstr(LINES - 2, 2, hint.c_str(), COLS - 4);
        refresh();
        int ch = getch();
        if (ch == KEY_UP || ch == 'k') {
            idx = (idx - 1 + static_cast<int>(items.size())) % static_cast<int>(items.size());
        } else if (ch == KEY_DOWN || ch == 'j') {
            idx = (idx + 1) % static_cast<int>(items.size());
        } else if (ch == KEY_PPAGE) {
            idx = std::max(0, idx - avail);
        } else if (ch == KEY_NPAGE) {
            idx = std::min(static_cast<int>(items.size()) - 1, idx + avail);
        } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
            return idx;
        } else if (ch == 27 || ch == 'q') {
            return -1;
        } else if (allow_rescan && ch == 'r') {
            return -2;
        }
    }
}

static bool prompt_text(const string& title, const string& label, bool mask,
                        bool allow_empty, string& value) {
    value.clear();
    while (true) {
        erase();
        attrset(A_BOLD);
        mvaddnstr(0, 1, title.c_str(), COLS - 2);
        attrset(A_NORMAL);
        mvhline(1, 1, '-', COLS - 2);
        mvaddnstr(3, 2, label.c_str(), COLS - 4);
        string shown = mask ? string(value.size(), '*') : value;
        mvaddnstr(4, 2, shown.c_str(), COLS - 4);
        mvaddnstr(LINES - 2, 2, "Enter=OK  Esc=Cancel  Backspace=Delete", COLS - 4);
        refresh();
        int ch = getch();
        if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
            if (!allow_empty && value.empty()) {
                continue;
            }
            return true;
        }
        if (ch == 27) {
            return false;
        }
        if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
            if (!value.empty()) {
                value.pop_back();
            }
            continue;
        }
        if (ch >= 32 && ch <= 126) {
            if (value.size() < 128) {
                value.push_back(static_cast<char>(ch));
            }
        }
    }
}

static bool set_root_password_flow(bool required) {
    const string title = required ? "Root password required" : "Set root password";
    while (true) {
        string first;
        string second;
        if (!prompt_text(title, "New root password:", true, false, first)) {
            if (!required) {
                return false;
            }
            message_box("Root password required",
                        "A root password must be set before continuing.");
            continue;
        }
        if (first.find(':') != string::npos) {
            message_box("Root password",
                        "The ':' character is not allowed in the root password.");
            continue;
        }
        if (!prompt_text(title, "Confirm root password:", true, false, second)) {
            if (!required) {
                return false;
            }
            message_box("Root password required",
                        "A root password must be set before continuing.");
            continue;
        }
        if (first != second) {
            message_box("Root password", "The passwords do not match.");
            continue;
        }
        if (!set_root_password(first)) {
            message_box("Root password", "Failed to set the root password.");
            continue;
        }
        message_box("Root password", "Root password set.");
        return true;
    }
}

static bool wait_for_ipv4(const string& iface, int seconds, const string& title) {
    for (int left = seconds; left > 0; --left) {
        string ip = ipv4_of(iface);
        erase();
        attrset(A_BOLD);
        mvaddnstr(0, 1, title.c_str(), COLS - 2);
        attrset(A_NORMAL);
        mvhline(1, 1, '-', COLS - 2);
        mvprintw(3, 2, "Interface: %s", iface.c_str());
        if (ip.empty()) {
            mvprintw(5, 2, "Waiting for DHCP lease... %d s", left);
        } else {
            mvprintw(5, 2, "IPv4: %s", ip.c_str());
            refresh();
            return true;
        }
        mvaddnstr(LINES - 2, 2, "Please wait...", COLS - 4);
        refresh();
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    erase();
    attrset(A_BOLD);
    mvaddnstr(0, 1, title.c_str(), COLS - 2);
    attrset(A_NORMAL);
    mvhline(1, 1, '-', COLS - 2);
    mvprintw(3, 2, "No IPv4 address obtained for %s.", iface.c_str());
    mvprintw(5, 2, "Check the cable, DHCP, or the Wi-Fi password, then retry.");
    mvaddnstr(LINES - 2, 2, "Press any key...", COLS - 4);
    refresh();
    getch();
    return false;
}

static void wifi_flow() {
    vector<string> ifaces = wireless_interfaces();
    if (ifaces.empty()) {
        run_cmd("/usr/sbin/rfkill unblock wifi 2>/dev/null");
        std::this_thread::sleep_for(std::chrono::seconds(1));
        ifaces = wireless_interfaces();
    }
    if (ifaces.empty()) {
        message_box("Wi-Fi", "No wireless interface found.\n"
                             "Check the kernel driver/firmware for this Wi-Fi device.");
        return;
    }
    string iface;
    if (ifaces.size() == 1) {
        iface = ifaces[0];
    } else {
        int idx = select_menu("Select Wi-Fi interface", {}, ifaces,
                              "Enter=select  q=back");
        if (idx < 0) {
            return;
        }
        iface = ifaces[idx];
    }

    vector<WifiNetwork> nets;
    vector<string> items;
    string diag;
    bool need_scan = true;
    while (true) {
        if (need_scan) {
            erase();
            attrset(A_BOLD);
            mvaddnstr(0, 1, "Wi-Fi scan", COLS - 2);
            attrset(A_NORMAL);
            mvhline(1, 1, '-', COLS - 2);
            mvprintw(3, 2, "Scanning networks on %s...", iface.c_str());
            refresh();
            nets = scan_wifi(iface, diag);
            if (nets.empty()) {
                string msg = "No networks found on " + iface + ".";
                string detail = trim(diag);
                if (!detail.empty()) {
                    msg += "\n" + detail;
                }
                message_box("Wi-Fi", msg);
                return;
            }
            items.clear();
            for (const WifiNetwork& n : nets) {
                std::ostringstream oss;
                string ssid = n.ssid.size() > 28 ? n.ssid.substr(0, 28) : n.ssid;
                oss << std::left << std::setw(28) << ssid << " "
                    << std::setw(5) << n.signal << " dBm  "
                    << (n.secure ? "WPA/WPA2" : "Open");
                items.push_back(oss.str());
            }
            need_scan = false;
        }

        int idx = select_menu("Wi-Fi networks - " + iface,
                              {"SSID                         Signal  Security"},
                              items, "Enter=connect  r=rescan  q=back", true);
        if (idx == -1) {
            return;
        }
        if (idx == -2) {
            need_scan = true;
            continue;
        }

        const WifiNetwork& net = nets[idx];
        string password;
        if (net.secure) {
            if (!prompt_text("Wi-Fi password", "Password for \"" + net.ssid + "\":",
                             true, false, password)) {
                continue;
            }
            if (password.size() < 8) {
                message_box("Wi-Fi", "A WPA/WPA2 password must be at least 8 characters.");
                continue;
            }
        }

        if (!write_wifi_config(iface, net.ssid, password, net.secure)) {
            message_box("Wi-Fi", "Failed to write the Wi-Fi configuration.");
            return;
        }
        run_cmd("/usr/bin/systemctl restart wifi.service 2>&1");
        std::this_thread::sleep_for(std::chrono::seconds(3));
        run_cmd("/usr/bin/networkctl reconfigure " + iface + " >/dev/null 2>&1");
        if (wait_for_ipv4(iface, 30, "Wi-Fi: " + net.ssid)) {
            run_cmd("/usr/sbin/iw dev " + iface + " set power_save off 2>/dev/null");
            message_box("Wi-Fi", "Connected.\nSSID: " + net.ssid + "\nInterface: " +
                                     iface + "\nIPv4: " + ipv4_of(iface));
        } else {
            string link = trim(run_cmd("/usr/sbin/iw dev " + iface + " link 2>&1").out);
            message_box("Wi-Fi diagnostics",
                        "IPv4 was not obtained.\n\nLink status:\n" +
                            (link.empty() ? string("(no link information)") : link) +
                            "\n\nIf not connected, check password/security type.\n"
                            "If connected, check DHCP/networkd.");
        }
        return;
    }
}

static void wired_flow() {
    vector<string> ifaces = wired_interfaces();
    if (ifaces.empty()) {
        message_box("Wired network", "No wired interface found.");
        return;
    }
    vector<string> items;
    for (const string& iface : ifaces) {
        string ip = ipv4_of(iface);
        items.push_back(iface + "  " + (ip.empty() ? "no IPv4" : ip));
    }
    int idx = select_menu("Wired network", {"Select an Ethernet interface; DHCP is automatic."},
                          items, "Enter=select  q=back");
    if (idx < 0) {
        return;
    }
    const string iface = ifaces[idx];
    run_cmd("/usr/sbin/ip link set dev " + iface + " up 2>/dev/null");
    run_cmd("/usr/bin/networkctl reconfigure " + iface + " >/dev/null 2>&1");
    if (wait_for_ipv4(iface, 30, "Wired: " + iface)) {
        message_box("Wired network", "Connected on " + iface + "\nIPv4: " + ipv4_of(iface));
    }
}

static void proxy_flow() {
    string value;
    if (!prompt_text("Set HTTP/HTTPS proxy",
                     "Proxy URL, e.g. http://127.0.0.1:7890 (blank clears):",
                     false, true, value)) {
        return;
    }
    value = trim(value);
    if (value.find_first_of(" \t\r\n") != string::npos) {
        message_box("Proxy", "Invalid proxy URL: it contains whitespace.");
        return;
    }
    if (value.empty()) {
        if (apply_proxy("")) {
            message_box("Proxy", "Proxy cleared.");
        } else {
            message_box("Proxy", "Failed to clear the proxy configuration.");
        }
        return;
    }
    if (value.find("://") == string::npos) {
        value = "http://" + value;
    }
    if (apply_proxy(value)) {
        message_box("Proxy", "Proxy set to:\n" + value +
                                 "\n\nApplied to apt and login shells.");
    } else {
        message_box("Proxy", "Failed to write the proxy configuration.");
    }
}

static void run_agent_flow() {
    const string path = "/opt/zoncise/harness/main";
    if (access(path.c_str(), X_OK) != 0) {
        message_box("Agent", "Zoncise harness not found:\n" + path);
        return;
    }

    def_prog_mode();
    endwin();
    std::fflush(stdout);

    pid_t pid = fork();
    if (pid == 0) {
        execl(path.c_str(), "main", static_cast<char*>(nullptr));
        std::perror("exec /opt/zoncise/harness/main");
        _exit(127);
    }

    int status = 0;
    bool failed = (pid < 0);
    if (!failed) {
        while (waitpid(pid, &status, 0) < 0) {
            if (errno != EINTR) {
                failed = true;
                break;
            }
        }
        if (!failed && WIFEXITED(status) && WEXITSTATUS(status) == 127) {
            failed = true;
        }
    }

    reset_prog_mode();
    clearok(stdscr, TRUE);
    curs_set(0);
    if (failed) {
        message_box("Agent", "Failed to start the Zoncise harness.");
    }
}

static void power_flow(bool reboot) {
    const string name = reboot ? "Reboot" : "Poweroff";
    const string text = reboot ? "Reboot the machine now?"
                               : "Power off the machine now?";
    if (!confirm_box(name, text)) {
        return;
    }

    def_prog_mode();
    endwin();
    std::fflush(stdout);
    if (reboot) {
        execl("/usr/sbin/reboot", "reboot", static_cast<char*>(nullptr));
    } else {
        execl("/usr/sbin/poweroff", "poweroff", static_cast<char*>(nullptr));
    }
    int err = errno;
    reset_prog_mode();
    clearok(stdscr, TRUE);
    curs_set(0);
    message_box(name, string("Failed to ") + (reboot ? "reboot" : "power off") +
                          ": " + std::strerror(err));
}

static void draw_main_screen(int selected) {
    erase();
    string title = "Zoncise - Network Setup";
    string battery = battery_summary();
    if (!battery.empty()) {
        title += "  " + battery;
    }
    attrset(A_BOLD);
    mvaddnstr(0, 1, title.c_str(), COLS - 2);
    attrset(A_NORMAL);
    mvhline(1, 1, '-', COLS - 2);

    vector<string> iface_lines;
    const vector<string> wifi = wireless_interfaces();
    const vector<string> wired = wired_interfaces();
    for (const string& iface : wifi) {
        if (iface_lines.size() >= 6) {
            break;
        }
        string ip = ipv4_of(iface);
        string extra = ip.empty() ? "no IPv4" : ip;
        string ssid = wifi_ssid_of(iface);
        if (!ssid.empty()) {
            extra += "  (" + ssid + ")";
        }
        iface_lines.push_back("Wi-Fi  " + iface + "  " + extra);
    }
    for (const string& iface : wired) {
        if (iface_lines.size() >= 6) {
            break;
        }
        string ip = ipv4_of(iface);
        iface_lines.push_back("Wired  " + iface + "  " +
                              (ip.empty() ? "no IPv4" : ip));
    }
    if (iface_lines.empty()) {
        iface_lines.push_back("No network interfaces found.");
    }

    const int desired_proxy_row =
        std::max(9, 4 + static_cast<int>(iface_lines.size()));
    const int max_menu_y = LINES - 2 - kMenuCount;
    int menu_y = std::min(std::max(desired_proxy_row + 2, 10),
                          std::max(3, max_menu_y));
    if (menu_y < 3) {
        menu_y = 3;
    }
    const int info_bottom = menu_y - 1;

    mvaddnstr(2, 1, ("IP address: " + local_ipv4_summary()).c_str(), COLS - 3);

    int row = 3;
    const int proxy_row = (info_bottom >= 5) ? info_bottom : -1;
    const int iface_limit = (proxy_row >= 0) ? proxy_row : info_bottom + 1;
    if (row < iface_limit) {
        mvaddnstr(row++, 1, "Interfaces:", COLS - 3);
        for (const string& line : iface_lines) {
            if (row >= iface_limit) {
                break;
            }
            mvaddnstr(row++, 2, line.c_str(), COLS - 4);
        }
    }
    if (proxy_row >= 0) {
        string proxy = current_proxy();
        mvaddnstr(proxy_row, 1,
                  ("Proxy: " + (proxy.empty() ? string("(not set)") : proxy)).c_str(),
                  COLS - 3);
    }

    const bool root_set = root_password_set();
    const vector<string> labels = {
        root_set ? "Change root password" : "Set root password (required)",
        "Wi-Fi: connect",
        "Wired network (DHCP)",
        "Set HTTP proxy",
        "Refresh status",
        "Agent",
        "Continue (root shell)",
        "Poweroff",
        "Reboot",
    };
    for (int i = 0; i < static_cast<int>(labels.size()); ++i) {
        if (menu_y + i >= LINES - 2) {
            break;
        }
        if (i == selected) {
            attron(A_REVERSE);
        }
        mvprintw(menu_y + i, 2, "%s %d. %s", i == selected ? ">" : " ", i + 1,
                 labels[i].c_str());
        if (i == selected) {
            attroff(A_REVERSE);
        }
    }
    mvaddnstr(LINES - 2, 2,
              "Arrows / j k select, Enter or 1-9 activate, q = continue",
              COLS - 4);
    refresh();
}

static void main_loop() {
    int selected = root_password_set() ? 1 : 0;
    while (true) {
        draw_main_screen(selected);
        int ch = getch();
        bool activate = false;
        if (ch == KEY_UP || ch == 'k') {
            selected = (selected + kMenuCount - 1) % kMenuCount;
        } else if (ch == KEY_DOWN || ch == 'j') {
            selected = (selected + 1) % kMenuCount;
        } else if (ch >= '1' && ch <= '9' && ch - '1' < kMenuCount) {
            selected = ch - '1';
            activate = true;
        } else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
            activate = true;
        } else if (ch == 'q' || ch == 27) {
            if (!root_password_set()) {
                message_box("Root password required",
                            "A root password must be set before continuing.");
                continue;
            }
            return;
        }
        if (!activate) {
            continue;
        }
        switch (selected) {
            case 0:
                set_root_password_flow(!root_password_set());
                break;
            case 1:
                wifi_flow();
                break;
            case 2:
                wired_flow();
                break;
            case 3:
                proxy_flow();
                break;
            case 4:
                break;
            case 5:
                if (!root_password_set()) {
                    message_box("Root password required",
                                "A root password must be set before continuing.");
                    break;
                }
                run_agent_flow();
                break;
            case 6:
                if (!root_password_set()) {
                    message_box("Root password required",
                                "A root password must be set before continuing.");
                    break;
                }
                return;
            case 7:
                if (!root_password_set()) {
                    message_box("Root password required",
                                "A root password must be set before continuing.");
                    break;
                }
                power_flow(false);
                break;
            case 8:
                if (!root_password_set()) {
                    message_box("Root password required",
                                "A root password must be set before continuing.");
                    break;
                }
                power_flow(true);
                break;
            default:
                break;
        }
    }
}

static void print_usage(const char* prog) {
    std::printf("Usage: %s [--shell-on-exit]\n", prog);
    std::printf("  --shell-on-exit  exec a login shell after the menu exits\n");
}

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--shell-on-exit") == 0) {
            g_shell_on_exit = true;
        } else if (std::strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        } else {
            print_usage(argv[0]);
            return 1;
        }
    }

    setlocale(LC_ALL, "");
    std::signal(SIGPIPE, SIG_IGN);
    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    set_escdelay(25);

    if (LINES < 14 || COLS < 50) {
        endwin();
        std::fprintf(stderr, "Terminal too small (need at least 50x14).\n");
        return 1;
    }

    run_cmd("/usr/sbin/rfkill unblock wifi 2>/dev/null");

    if (!root_password_set()) {
        set_root_password_flow(true);
    }

    main_loop();
    endwin();

    if (g_shell_on_exit) {
        execl("/bin/bash", "bash", "-l", static_cast<char*>(nullptr));
        std::perror("exec /bin/bash");
        return 127;
    }
    return 0;
}
