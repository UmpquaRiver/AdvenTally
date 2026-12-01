// SPDX-License-Identifier: GPL-3.0-or-later
#include "domain/tally.h"

#include <QTest>

#include <vector>

using adv::BindingTally;
using adv::TallyState;

Q_DECLARE_METATYPE(TallyState)

namespace {
constexpr BindingTally kLive{.sourceConnected = true, .program = true, .preview = false};
constexpr BindingTally kPreview{.sourceConnected = true, .program = false, .preview = true};
constexpr BindingTally kIdle{.sourceConnected = true, .program = false, .preview = false};
constexpr BindingTally kLost{.sourceConnected = false, .program = false, .preview = false};
// A disconnected source may still carry its last-known flags; they must be ignored.
constexpr BindingTally kLostStaleLive{.sourceConnected = false, .program = true, .preview = false};
} // namespace

class TestTally : public QObject {
    Q_OBJECT

private slots:
    void resolve_data()
    {
        QTest::addColumn<std::vector<BindingTally>>("bindings");
        QTest::addColumn<TallyState>("expected");

        QTest::newRow("no bindings") << std::vector<BindingTally>{} << TallyState::Off;
        QTest::newRow("single live") << std::vector{kLive} << TallyState::Program;
        QTest::newRow("single preview") << std::vector{kPreview} << TallyState::Preview;
        QTest::newRow("single idle") << std::vector{kIdle} << TallyState::Off;
        QTest::newRow("single lost") << std::vector{kLost} << TallyState::Unknown;
        QTest::newRow("program beats preview") << std::vector{kPreview, kLive} << TallyState::Program;
        QTest::newRow("preview beats idle") << std::vector{kIdle, kPreview} << TallyState::Preview;
        QTest::newRow("all lost") << std::vector{kLost, kLost} << TallyState::Unknown;
        QTest::newRow("stale flags of lost source ignored") << std::vector{kLostStaleLive} << TallyState::Unknown;
        QTest::newRow("live on one, other lost") << std::vector{kLost, kLive} << TallyState::Program;
        QTest::newRow("idle on one, other lost") << std::vector{kLost, kIdle} << TallyState::Off;
    }

    void resolve()
    {
        QFETCH(std::vector<BindingTally>, bindings);
        QFETCH(TallyState, expected);
        QCOMPARE(adv::resolveStationTally(bindings), expected);
    }

    void wireNamesRoundTrip()
    {
        for (auto s : {TallyState::Off, TallyState::Preview, TallyState::Program, TallyState::Unknown}) {
            const auto name = adv::toWireName(s);
            QCOMPARE(adv::tallyStateFromWireName(QString(name)), s);
        }
    }

    void wireNamesMatchV1Protocol()
    {
        // docs/protocol-v1.md: the web remote's CSS classes depend on these exact strings.
        QCOMPARE(adv::toWireName(TallyState::Program), QLatin1StringView("program"));
        QCOMPARE(adv::toWireName(TallyState::Preview), QLatin1StringView("preview"));
        QCOMPARE(adv::toWireName(TallyState::Off), QLatin1StringView("off"));
    }

    void unknownWireNameRejected()
    {
        QCOMPARE(adv::tallyStateFromWireName(u"LIVE"), std::nullopt);
        QCOMPARE(adv::tallyStateFromWireName(u""), std::nullopt);
    }
};

QTEST_APPLESS_MAIN(TestTally)
#include "tst_tally.moc"
