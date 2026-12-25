#include "mcp.h"
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

static QString binary() {
  return QDir::homePath() + "/.local/bin/retrobridge-mcp";
}
bool Mcp::classicAvailable() const {
  return QFileInfo::exists(QDir::homePath() +
                           "/.local/share/retrobridge/pair.key") &&
         QFileInfo::exists(QDir::homePath() +
                           "/.local/lib/retrobridge/agent.py");
}
QString Mcp::accessPath() const {
  return QDir::homePath() + "/.local/share/retrobridge-access/" +
         (classic ? "retrobridge" : "retrobridge-community") + ".json";
}
QString Mcp::config() const {
  QJsonArray args;
  if (classic)
    args.append("--classic");
  QJsonObject command{{"command", binary()}, {"args", args}};
  QJsonObject servers{{"retrobridge", command}};
  return QString::fromUtf8(
      QJsonDocument(QJsonObject{{"mcpServers", servers}}).toJson());
}
void Mcp::copyConfig() { QGuiApplication::clipboard()->setText(config()); }
QVariantMap Mcp::grants() const {
  QFile f(accessPath());
  if (!f.open(QIODevice::ReadOnly))
    return {};
  auto d = QJsonDocument::fromJson(f.read(1024)).toVariant().toMap();
  auto remaining =
      d.value("until").toLongLong() - QDateTime::currentSecsSinceEpoch();
  return remaining > 0 && remaining <= 900 ? d : QVariantMap{};
}
void Mcp::allow(bool operations, bool screen, bool input, bool power) {
  auto path = accessPath();
  if (!(operations || screen || input || power)) {
    if (QFileInfo::exists(path) && !QFile::remove(path))
      message = "Could not revoke access.";
    else
      message = "Read-only access restored.";
  } else {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    QJsonObject d{{"operations", operations},
                  {"screen", screen},
                  {"input", input},
                  {"power", power},
                  {"until", QDateTime::currentSecsSinceEpoch() + 900}};
    auto bytes = QJsonDocument(d).toJson();
    bool ok = f.open(QIODevice::WriteOnly) &&
              f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) &&
              f.write(bytes) == bytes.size() && f.commit();
    message = ok ? "Access granted for 15 minutes."
                 : "Could not save access settings.";
  }
  emit updated();
}
Mcp::Mcp(QObject *parent) : QObject(parent) {
  connect(&client, &QProcess::readyReadStandardOutput, this, [this] {
    while (client.canReadLine()) {
      auto reply = QJsonDocument::fromJson(client.readLine()).object();
      if (reply.contains("items")) {
        items = reply.value("items").toArray().toVariantList();
        message = "Connected · MCP " + reply.value("version").toString();
      } else {
        message = reply.value("text").toString();
        auto image = reply.value("image").toString();
        picture =
            image.isEmpty() ? QString() : "data:image/png;base64," + image;
      }
      waiting = false;
      emit updated();
    }
  });
  connect(&client, &QProcess::readyReadStandardError, this,
          [this] { client.readAllStandardError(); });
  connect(&client, &QProcess::finished, this, [this] {
    waiting = false;
    items.clear();
    message = "Client disconnected. Check the MCP installation.";
    emit updated();
  });
  connect(&client, &QProcess::errorOccurred, this, [this](auto) {
    waiting = false;
    message = "Cannot launch retrobridge-mcp.";
    emit updated();
  });
  connect(&expiry, &QTimer::timeout, this, &Mcp::updated);
}
Mcp::~Mcp() { close(); }
void Mcp::open(bool useClassic) {
  close();
  classic = useClassic && classicAvailable();
  message = "Connecting…";
  waiting = true;
  emit updated();
  QStringList args{"--console"};
  if (classic)
    args << "--classic";
  client.start(binary(), args);
  expiry.start(5000);
}
void Mcp::close() {
  expiry.stop();
  if (client.state() != QProcess::NotRunning) {
    client.closeWriteChannel();
    if (!client.waitForFinished(600)) {
      client.kill();
      client.waitForFinished(500);
    }
  }
  items.clear();
  picture.clear();
  message.clear();
  waiting = false;
  emit updated();
}
void Mcp::call(int index, const QString &arguments) {
  if (waiting || index < 0 || index >= items.size() ||
      client.state() != QProcess::Running)
    return;
  QJsonObject d{{"index", index}, {"arguments", arguments}};
  waiting = true;
  picture.clear();
  message = "Running…";
  emit updated();
  client.write(QJsonDocument(d).toJson(QJsonDocument::Compact) + "\n");
}
