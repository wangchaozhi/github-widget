#pragma once

#include "GitHubClient.h"

#include <QWidget>

class QVariantAnimation;

namespace Theme {
inline const QColor Bg{13, 17, 23, 246};
inline const QColor Card{"#161b22"};
inline const QColor Hover{"#1c2129"};
inline const QColor Border{"#30363d"};
inline const QColor Text{"#e6edf3"};
inline const QColor Muted{"#8b949e"};
inline const QColor Link{"#58a6ff"};
} // namespace Theme

// A card showing one number with a count-up animation.
class StatCard : public QWidget {
    Q_OBJECT
public:
    StatCard(const QString &title, const QColor &accent, QWidget *parent = nullptr);
    void setValue(int value);
    QSize sizeHint() const override { return {128, 64}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QString m_title;
    QColor m_accent;
    double m_shown = 0;
    bool m_hasValue = false;
    QVariantAnimation *m_anim;
};

// GitHub-style contribution calendar.
class HeatmapWidget : public QWidget {
    Q_OBJECT
public:
    explicit HeatmapWidget(QWidget *parent = nullptr);
    void setWeeks(const QVector<QVector<ContributionDay>> &weeks);

    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override;
    QSize sizeHint() const override { return {400, heightForWidth(400)}; }

protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;

private:
    int weekCount() const;
    double step() const;
    QRectF cellRect(int week, int row) const;
    int level(int count) const;
    const ContributionDay *dayAt(int week, int row) const;

    QVector<QVector<ContributionDay>> m_weeks;
    int m_max = 0;
    int m_thresholds[3] = {0, 0, 0};
    int m_hoverWeek = -1, m_hoverRow = -1;
};

struct LangSlice {
    QString name;
    QColor color;
    int count = 0;
};

// Stacked bar + legend of repository languages.
class LanguageBar : public QWidget {
    Q_OBJECT
public:
    explicit LanguageBar(QWidget *parent = nullptr);
    void setSlices(const QVector<LangSlice> &slices);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QVector<LangSlice> m_slices;
    int m_total = 0;
};

// One clickable repository row.
class RepoItem : public QWidget {
    Q_OBJECT
public:
    explicit RepoItem(const RepoInfo &repo, bool showActiveTime = false, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;

private:
    RepoInfo m_repo;
    bool m_showActiveTime = false;
    bool m_hover = false;
};
