// SPDX-License-Identifier: MIT
#pragma once
#include <QObject>
#include "graphics/AppearancePalette.h"
class QApplication;
class QString;
class QJsonArray;
namespace Mattermost {
class ThreadAppearance final : public QObject {
    Q_OBJECT
public:
    static ThreadAppearance& instance();
    const AppearancePalette::ThreadColors& colors() const { return colors_; }
    void apply(const AppearancePalette::ThreadColors& colors);
signals:
    void changed();
private:
    AppearancePalette::ThreadColors colors_;
};

QString serverAppearanceMode(const QJsonArray& preferences);
void updateServerAppearance(const QJsonArray& preferences);
void initializeApplicationAppearance(QApplication& app);
QString effectiveApplicationColorScheme();
}
