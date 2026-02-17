/*
 * подсчёт уникальных IPv6 в файле.
 * если файл небольшой — читаем всё в память и считаем через set.
 * если большой — режем на куски, каждый сортируем, потом сливаем и за один проход
 * считаем уникальные. так влезаем в лимит по памяти.
 * ускорить можно распараллелив: один поток читает следующий кусок, другой в это время
 * сортирует и пишет предыдущий. или буфер побольше. для приблизительной оценки
 * можно было бы hyperloglog использовать, но тут нужен точный ответ.
 */

#include <algorithm>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_set>
#include <vector>
#include <cctype>

// если строк не больше этого — грузим всё в память
const size_t MAX_LINES_FOR_IN_MEMORY = 1'000'000u;

// строк в одном куске при внешней сортировке, чтобы влезало в память
const size_t CHUNK_LINES = 15'000'000u;
const size_t CANONICAL_IPV6_LEN = 39u;

// нормализация ipv6: 8 групп по 4 hex-цифры, нижний регистр

static int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

// одну группу hex дополняем до 4 символов нулями слева
static std::string normalize_group(const std::string& g) {
    std::string out;
    out.reserve(4);
    for (char c : g) {
        int d = hex_digit(c);
        if (d >= 0)
            out += (d < 10) ? static_cast<char>('0' + d) : static_cast<char>('a' + d - 10);
    }
    while (out.size() < 4)
        out = "0" + out;
    return out;
}

// переводим адрес в канонический вид (:: раскрываем, нули дополняем, регистр нижний)
std::string canonical_ipv6(const std::string& line) {
    std::vector<std::string> parts;
    std::string cur;
    for (size_t i = 0; i <= line.size(); ++i) {
        char c = (i < line.size()) ? line[i] : ':';
        if (c == ':') {
            parts.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    if (!cur.empty())
        parts.push_back(cur);

    std::vector<std::string> groups;
    for (const auto& p : parts) {
        if (!p.empty())
            groups.push_back(normalize_group(p));
    }

    int zero_groups = 8 - static_cast<int>(groups.size());
    if (zero_groups < 0) zero_groups  = 0 ;

    std::string result;
    result.reserve(CANONICAL_IPV6_LEN);
    size_t g_idx  = 0;
    bool zeros_inserted = false;

    for (size_t i = 0; i < parts.size(); ++i) {
        if (parts[i].empty()) {
            if (!zeros_inserted && g_idx == 0) {
                for (int z = 0; z < zero_groups; ++z) {
                    if (!result.empty()) result += ':';
                    result += "0000";
                }
                zeros_inserted = true;
            } else if (!zeros_inserted && zero_groups > 0) {
                for (int z = 0; z < zero_groups; ++z) {
                    if (!result.empty()) result += ':';
                    result += "0000";
                }
                zeros_inserted = true;
            }
        } else {
            if (!result.empty()) result += ':';
            result += groups[g_idx++];
        }
    }

    if (g_idx == static_cast<size_t>(8 - zero_groups) && zero_groups > 0 && !zeros_inserted) {
        for (int z = 0; z < zero_groups; ++z) {
            if (!result.empty()) result += ':';
            result += "0000";
        }
    }
    return result;
}

// для маленьких файлов: читаем всё, нормализуем, кидаем в set — размер set и есть ответ
uint64_t solve_in_memory(std::ifstream& in, const std::string& output_path) {
    std::unordered_set<std::string> unique;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty())
            unique.insert(canonical_ipv6(line));
    }
    std::ofstream out(output_path);
    out << unique.size() << '\n';
    return unique.size();
}

// большой файл: режем на куски, каждый сортируем и пишем во временный файл

// один такой временный файл с отсортированным куском
struct Run {
    std::ifstream file;
    std::string current;
    bool has_next;
};

// читаем кусок строк, нормализуем, сортируем, пишем в tmp-файл
static bool process_chunk(std::ifstream& in, std::vector<std::string>& buffer,
                         int run_id, const std::string& tmp_prefix) {
    buffer.clear();
    std::string line;
    while (buffer.size() < CHUNK_LINES && std::getline(in, line)) {
        if (!line.empty())
            buffer.push_back(canonical_ipv6(line));
    }
    if (buffer.empty()) return false;

    std::sort(buffer.begin(), buffer.end());

    std::string path  = tmp_prefix + "_run_" + std::to_string(run_id) + ".tmp";
    std::ofstream out(path);
    for (const auto& s : buffer)
        out << s << '\n';
    return true;
}

// сливаем все tmp в один отсортированный поток и считаем уникальные за один проход
uint64_t merge_runs_and_count(const std::string& tmp_prefix, int num_runs,
                              const std::string& output_path) {
    std::vector<Run> runs(num_runs);
    for (int i = 0; i < num_runs; ++i) {
        std::string path = tmp_prefix + "_run_" + std::to_string(i) + ".tmp";
        runs[i].file.open(path);
        runs[i].has_next  = static_cast<bool>(std::getline(runs[i].file, runs[i].current));
    }

    uint64_t unique_count = 0;
    std::string prev;
    std::ofstream out(output_path);

    for (;;) {
        std::string* min_line  = nullptr ;
        for (int i = 0; i < num_runs; ++i) {
            if (!runs[i].has_next) continue;
            if (min_line == nullptr || runs[i].current < *min_line)
                min_line  = &runs[i].current;
        }
        if (min_line == nullptr) break;

        if (prev.empty() || *min_line != prev) {
            ++unique_count;
            prev = *min_line;
        }

        for (int i = 0; i < num_runs; ++i) {
            if (min_line == &runs[i].current) {
                runs[i].has_next = static_cast<bool>(std::getline(runs[i].file, runs[i].current));
                break;
            }
        }
    }

    out << unique_count << '\n';
    return unique_count;
}

void cleanup_tmp_files(const std::string& tmp_prefix, int num_runs) {
    for (int i = 0; i < num_runs; ++i) {
        std::string path  = tmp_prefix + "_run_" + std::to_string(i) + ".tmp" ;
        std::remove(path.c_str());
    }
}

// смотрим сколько строк — решим, грузить всё в память или резать на куски. для огромных файлов даже не считаем
size_t count_lines(std::ifstream& in) {
    in.seekg(0, std::ios::end);
    std::streampos end_pos = in.tellg();
    in.seekg(0);
    const size_t approx_1M_lines_bytes = 50u * 1024 * 1024;
    if (end_pos > static_cast<std::streampos>(approx_1M_lines_bytes))
        return MAX_LINES_FOR_IN_MEMORY + 1;
    size_t n = 0;
    std::string line;
    while (std::getline(in, line))
        ++n;
    in.clear();
    in.seekg(0);
    return n;
}

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::cerr << "Usage: " << (argc ? argv[0] : "solution") << " <input.txt> <output.txt>\n";
        return 1;
    }
    std::string input_path(argv[1]);
    std::string output_path  = argv[2] ;

    std::ifstream in(input_path);
    if (!in) {
        std::cerr << "Cannot open input file.\n";
        return 1;
    }

    // по числу строк решаем: всё в память или резать на куски
    size_t total_lines  = count_lines(in);
    if (total_lines <= MAX_LINES_FOR_IN_MEMORY) {
        solve_in_memory(in, output_path);
        return 0;
    }

    // внешняя сортировка: кусками читаем, сортируем, пишем во временные файлы
    in.clear();
    in.seekg(0);
    const std::string tmp_prefix = "ipv6_run";
    std::vector<std::string> buffer;
    buffer.reserve(CHUNK_LINES);
    int run_id  = 0;

    // можно ускорить: один поток читает следующий кусок, другой в это время сортирует и пишет предыдущий
    while (process_chunk(in, buffer, run_id, tmp_prefix))
        ++run_id;
    in.close();

    if (run_id == 0) {
        std::ofstream out(output_path);
        out << "0\n";
        return 0;
    }

    merge_runs_and_count(tmp_prefix, run_id, output_path);
    cleanup_tmp_files(tmp_prefix, run_id);
    return 0;
}
