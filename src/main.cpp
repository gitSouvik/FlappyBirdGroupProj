#include <QApplication>

#include "gamewidget.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("RetroQt"));
    QCoreApplication::setApplicationName(QStringLiteral("FlappyBird"));

    GameWidget w;
    QObject::connect(&app, &QApplication::applicationStateChanged, &w, [&w](Qt::ApplicationState state) {
        if (state == Qt::ApplicationSuspended || state == Qt::ApplicationInactive) {
            w.onAppPause();
        } else if (state == Qt::ApplicationActive) {
            w.onAppResume();
        }
    });

#ifdef Q_OS_ANDROID
    w.showFullScreen();
#else
    w.show();
#endif
    return app.exec();
}
