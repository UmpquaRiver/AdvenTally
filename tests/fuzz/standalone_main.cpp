// SPDX-License-Identifier: GPL-3.0-or-later
//
// A stand-in for libFuzzer's main when the compiler has no -fsanitize=fuzzer
// (GCC, MSVC): replays the seed corpus and a few thousand deterministic
// random and mutated inputs. Not fuzzing, but it keeps the targets building
// and catches crashes on every ordinary test run.
//
//   fuzz_x [files or directories...] [-runs=N]
#include <QByteArray>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>

#include <cstdint>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size);

namespace {
void run(const QByteArray &input)
{
    LLVMFuzzerTestOneInput(reinterpret_cast<const std::uint8_t *>(input.constData()),
                           static_cast<std::size_t>(input.size()));
}
} // namespace

int main(int argc, char **argv)
{
    int runs = 5000;
    std::vector<QByteArray> seeds;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg.rfind("-runs=", 0) == 0) {
            runs = std::stoi(arg.substr(6));
            continue;
        }
        const QString path = QString::fromLocal8Bit(argv[i]);
        QStringList files;
        if (QFileInfo(path).isDir()) {
            QDirIterator it(path, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext())
                files.append(it.next());
        } else {
            files.append(path);
        }
        for (const auto &f : files) {
            QFile file(f);
            if (file.open(QIODevice::ReadOnly))
                seeds.push_back(file.readAll());
        }
    }
    for (const auto &s : seeds)
        run(s);

    std::mt19937 rng(20261201);
    auto byte = [&rng] { return static_cast<char>(rng() & 0xFF); };
    for (int i = 0; i < runs; ++i) {
        QByteArray input;
        if (!seeds.empty() && (i % 2) == 0) {
            input = seeds[rng() % seeds.size()];
            const int edits = 1 + int(rng() % 8);
            for (int e = 0; e < edits; ++e) {
                const auto at = input.isEmpty() ? 0 : qsizetype(rng() % std::uint32_t(input.size()));
                switch (rng() % 4) {
                case 0: if (!input.isEmpty()) input[at] = byte(); break;
                case 1: input.insert(at, byte()); break;
                case 2: if (!input.isEmpty()) input.remove(at, 1 + qsizetype(rng() % 4)); break;
                default: input.truncate(at); break;
                }
            }
        } else {
            input.resize(qsizetype(rng() % 600));
            for (auto &c : input)
                c = byte();
        }
        run(input);
    }
    std::printf("%zu seeds and %d generated inputs: no crash\n", seeds.size(), runs);
    return 0;
}
