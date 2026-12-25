#include "backend.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoopLocker>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTemporaryFile>
#include <QThreadPool>
#include <QTimer>
#include <sys/stat.h>

static bool valid(const QString &path) {
  QFileInfo info(path);
  return info.isDir() && !info.isSymLink();
}
Backend::Backend(QObject *parent, QString path)
    : QObject(parent),
      folder(path.isEmpty() ? QDir::homePath() + "/RetroBridge Files" : path) {
  sandbox = !path.isEmpty();
  root =
      sandbox ? path : QDir::homePath() + "/.local/share/retrobridge-community";
  for (const QString &p :
       {folder, folder + "/To XP", folder + "/From XP", root, root + "/Sent"})
    if (valid(p) && !watcher.directories().contains(p))
      watcher.addPath(p);
  if (sandbox)
    profile = {
        {"name", "Sample PC"}, {"host", "10.0.0.2"}, {"account", "Player"}};
  else {
    connect(
        &enrollment, &QProcess::finished, this,
        [this](int code, QProcess::ExitStatus exit) {
          operation.clear();
          if (code || exit != QProcess::NormalExit) {
            setupError =
                QString::fromUtf8(enrollment.readAllStandardError()).trimmed();
            if (setupError.isEmpty())
              setupError = "Could not create the pairing kit.";
          } else {
            loadProfile();
            QDesktopServices::openUrl(QUrl::fromLocalFile(root + "/XP Setup"));
          }
          emit updated();
        });
    connect(&enrollment, &QProcess::errorOccurred, this, [this](auto) {
      operation.clear();
      setupError = "Install Python 3.13 or newer.";
      emit updated();
    });
    connect(&automatic, &QTimer::timeout, this, [this] {
      if (state == "offline" && status()["online"].toBool())
        refresh(false);
      auto age = QDateTime::currentSecsSinceEpoch() -
                 cached.value("time").toLongLong();
      if (cached.value("online").toBool() && age >= 0 && age < 9)
        return;
      if (sync.state() == QProcess::NotRunning && operation.isEmpty())
        sync.start(
            "/usr/bin/python3",
            {QDir::homePath() + "/.local/lib/retrobridge-community/agent.py",
             "poll"});
    });
    loadProfile();
  }
  stale.setSingleShot(true);
  connect(&stale, &QTimer::timeout, this, &Backend::updated);
  connect(&watcher, &QFileSystemWatcher::directoryChanged, this,
          &Backend::readState);
  connect(&worker, &QProcess::finished, this,
          [this](int code, QProcess::ExitStatus exit) {
            result = code == 0 && exit == QProcess::NormalExit ? operation
                                                               : "failed";
            bool sessionChange = operation.startsWith("private-");
            operation.clear();
            if (sessionChange)
              refresh(false);
            if (result == "updates")
              result =
                  QString::fromUtf8(worker.readAllStandardOutput()).trimmed();
            worker.readAll();
            worker.readAllStandardError();
            readState();
          });
  connect(&worker, &QProcess::errorOccurred, this, [this](auto) {
    operation.clear();
    result = "failed";
    emit updated();
  });
  readState();
  connect(&watcher, &QFileSystemWatcher::directoryChanged, this,
          &Backend::contents);
  expiry.setSingleShot(true);
  expiry.setTimerType(Qt::PreciseTimer);
  connect(&expiry, &QTimer::timeout, this, &Backend::linkChanged);
  connect(&watcher, &QFileSystemWatcher::directoryChanged, this,
          &Backend::checkLink);
  connect(&watcher, &QFileSystemWatcher::fileChanged, this,
          &Backend::checkLink);
  checkLink();
  connect(&probe, &QProcess::finished, this,
          [this](int code, QProcess::ExitStatus exit) {
            state =
                code == 0 && exit == QProcess::NormalExit
                    ? QString::fromUtf8(probe.readAllStandardOutput()).trimmed()
                    : "failed";
            if (opening && state == "private" &&
                !QProcess::startDetached(
                    "/usr/bin/python3",
                    {QDir::homePath() +
                     "/.local/lib/retrobridge-community/view.py"}))
              state = "failed";
            if (opening && state == "ready") {
              state = QProcess::startDetached(
                          QDir::homePath() +
                              "/.local/lib/retrobridge-community/desktop",
                          QStringList{})
                          ? "pending"
                          : "failed";
            }
            emit changed();
          });
  connect(&probe, &QProcess::errorOccurred, this, [this](auto) {
    state = "failed";
    emit changed();
  });
}
void Backend::checkLink() {
  QString path = folder + "/.retrobridge-link";
  QFileInfo marker(path);
  bool before = linked();
  expiry.stop();
  if (valid(folder) && marker.isFile() && !marker.isSymLink()) {
    if (!watcher.files().contains(path))
      watcher.addPath(path);
    auto age = marker.lastModified().msecsTo(QDateTime::currentDateTime());
    QFile file(path);
    if (age >= 0 && age < 75000 && file.open(QIODevice::ReadOnly) &&
        file.read(5) == "RB1\n")
      expiry.start(int(75000 - age));
  }
  if (before != linked())
    emit linkChanged();
}
void Backend::refresh(bool launch) {
  if (sandbox || profile.isEmpty())
    return;
  readState();
  checkLink();
  if (probe.state() != QProcess::NotRunning)
    return;
  if (valid(folder) && watcher.directories().isEmpty())
    watcher.addPath(folder);
  emit contents();
  QFile script(":/check.sh");
  if (!script.open(QIODevice::ReadOnly)) {
    state = "failed";
    emit changed();
    return;
  }
  state = "checking";
  opening = launch;
  emit changed();
  probe.start("/usr/bin/timeout",
              {"10", "bash", "-c", QString::fromUtf8(script.readAll()),
               "retrobridge", launch ? "open" : "check"});
}
QStringList Backend::files() const {
  if (!valid(folder))
    return {};
  QStringList list;
  for (auto &pair : QList<QPair<QString, QString>>{{folder + "/To XP", "…  "},
                                                   {folder + "/From XP", "↓  "},
                                                   {root + "/Sent", "↑  "}}) {
    if (!valid(pair.first))
      continue;
    for (const auto &name :
         QDir(pair.first)
             .entryList(QDir::Files | QDir::NoSymLinks, QDir::Time)
             .mid(0, 40))
      list.append(pair.second + name);
  }
  return list;
}
void Backend::loadProfile() {
  QFile file(root + "/profile.json");
  if (!file.open(QIODevice::ReadOnly))
    return;
  profile = QJsonDocument::fromJson(file.read(4096)).toVariant().toMap();
  if (profile.isEmpty())
    return;
  for (auto p :
       {root, folder, folder + "/To XP", folder + "/From XP", root + "/Sent"})
    if (valid(p) && !watcher.directories().contains(p))
      watcher.addPath(p);
  if (!automatic.isActive()) {
    automatic.start(2500);
    QTimer::singleShot(0, this, [this] {
      QMetaObject::invokeMethod(&automatic, "timeout");
      refresh(false);
    });
  }
}
void Backend::pair(const QString &name, const QString &host,
                   const QString &account, const QString &mac) {
  if (sandbox || !profile.isEmpty() || !operation.isEmpty())
    return;
  operation = "create";
  setupError.clear();
  emit updated();
  enrollment.start(
      "/usr/bin/python3",
      {QDir::homePath() + "/.local/lib/retrobridge-community/pairing.py",
       "create", name.trimmed(), host.trimmed(), account.trimmed(),
       mac.trimmed()});
}
void Backend::exportKit() {
  if (sandbox || profile.isEmpty() || !operation.isEmpty())
    return;
  operation = "export";
  setupError.clear();
  emit updated();
  enrollment.start(
      "/usr/bin/python3",
      {QDir::homePath() + "/.local/lib/retrobridge-community/pairing.py",
       "export"});
}
void Backend::showFolder() {
  if (!valid(folder) ||
      !QDesktopServices::openUrl(QUrl::fromLocalFile(folder))) {
    state = "folder";
    emit changed();
  }
}
bool Backend::copyOne(const QUrl &url, const QString &path) {
  if (!url.isLocalFile() || !url.host().isEmpty() || !valid(path))
    return false;
  QFileInfo src(url.toLocalFile());
  struct stat st{};
  if (src.fileName().compare("RetroBridge.pair", Qt::CaseInsensitive) == 0 ||
      src.fileName().compare("RetroBridge.key", Qt::CaseInsensitive) == 0 ||
      src.isSymLink() || src.isHidden() ||
      stat(QFile::encodeName(src.filePath()), &st) || !S_ISREG(st.st_mode))
    return false;
  QDir dir(path);
  auto dest = dir.filePath(src.fileName());
  if (QFileInfo::exists(dest))
    return false;
  // Publish only complete files. A simultaneous deposit cannot overwrite
  // another one.
  QFile file(src.filePath());
  QTemporaryFile temp(dir.filePath(".incoming-XXXXXX"));
  if (!file.open(QIODevice::ReadOnly) || !temp.open())
    return false;
  QByteArray buffer(1024 * 1024, Qt::Uninitialized);
  while (true) {
    auto n = file.read(buffer.data(), buffer.size());
    if (n < 0)
      return false;
    if (!n)
      break;
    if (temp.write(buffer.constData(), n) != n)
      return false;
  }
  if (!temp.flush() || !valid(path) || !temp.rename(dest))
    return false;
  temp.setAutoRemove(false);
  return true;
}
void Backend::stage(const QList<QUrl> &urls) {
  if (busy || urls.isEmpty())
    return;
  if (!valid(folder) || !valid(folder + "/To XP")) {
    failed = true;
    emit contents();
    return;
  }
  busy = true;
  failed = false;
  emit contents();
  auto lock = std::make_shared<QEventLoopLocker>();
  QThreadPool::globalInstance()->start(
      [this, urls, path = folder + "/To XP", lock] {
        bool ok = true;
        for (const auto &url : urls)
          if (!copyOne(url, path))
            ok = false;
        QMetaObject::invokeMethod(
            this,
            [this, ok, lock] {
              busy = false;
              failed = !ok;
              emit contents();
            },
            Qt::QueuedConnection);
      });
}

void Backend::readState() {
  QFile file(root + "/state.json");
  if (file.open(QIODevice::ReadOnly)) {
    cached = QJsonDocument::fromJson(file.read(65536)).toVariant().toMap();
    auto left =
        cached["time"].toLongLong() + 50 - QDateTime::currentSecsSinceEpoch();
    if (left > 0 && left <= 50)
      stale.start(int(left * 1000));
    else
      stale.stop();
  }
  emit updated();
}
QVariantMap Backend::status() const {
  auto data = cached;
  QFile progress(root + "/progress.json");
  if (progress.open(QIODevice::ReadOnly)) {
    auto item =
        QJsonDocument::fromJson(progress.read(4096)).toVariant().toMap();
    auto age = QDateTime::currentSecsSinceEpoch() - item["time"].toLongLong();
    if (age >= 0 && age < 25)
      data["progress"] = item;
  }
  data["online"] = (stale.isActive() || data.contains("progress")) &&
                   cached.value("online").toBool();
  data["remember"] = QFileInfo::exists(root + "/remember");
  data["clipboard"] = QFileInfo::exists(root + "/clipboard");
  return data;
}
void Backend::act(const QString &action) {
  static const QRegularExpression allowed(
      "^(game-([0-9]|1[01])|restart|shutdown|wake|updates|tray-on|tray-off|"
      "verify|sync|backup|clipboard|forget|"
      "remember|private-start|private-stop)$");
  if (sandbox || worker.state() != QProcess::NotRunning ||
      !allowed.match(action).hasMatch())
    return;
  operation = action;
  result.clear();
  emit updated();
  if (action == "updates") {
    worker.start(QDir::homePath() + "/.local/bin/retrobridge-update",
                 QStringList{});
    return;
  }
  if (action.startsWith("tray-")) {
    worker.start("systemctl",
                 {"--user", action == "tray-on" ? "enable" : "disable", "--now",
                  "retrobridge-community.service"});
    return;
  }
  if (action.startsWith("private-")) {
    worker.start(QDir::homePath() + "/.local/lib/retrobridge-community/private",
                 {action.mid(8)});
    return;
  }
  worker.start("/usr/bin/python3",
               {QDir::homePath() + "/.local/lib/retrobridge-community/agent.py",
                action});
}
void Backend::browse(const QString &key) {
  const QMap<QString, QString> paths = {{"in", folder + "/From XP"},
                                        {"out", folder + "/To XP"},
                                        {"sent", root + "/Sent"},
                                        {"backup", root + "/Backups"}};
  if (!paths.contains(key) || !valid(paths[key]) ||
      !QDesktopServices::openUrl(QUrl::fromLocalFile(paths[key]))) {
    result = "failed";
    emit updated();
  }
}
