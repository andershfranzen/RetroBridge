#pragma once
#include <QFileSystemWatcher>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

class Backend : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString state MEMBER state NOTIFY changed)
  Q_PROPERTY(QStringList files READ files NOTIFY contents)
  Q_PROPERTY(bool linked READ linked NOTIFY linkChanged)
  Q_PROPERTY(bool busy MEMBER busy NOTIFY contents)
  Q_PROPERTY(bool failed MEMBER failed NOTIFY contents)
  Q_PROPERTY(QVariantMap status READ status NOTIFY updated)
  Q_PROPERTY(QString operation MEMBER operation NOTIFY updated)
  Q_PROPERTY(QString result MEMBER result NOTIFY updated)
public:
  QVariantMap status() const;
  Q_INVOKABLE void act(const QString &action);
  Q_INVOKABLE void browse(const QString &key);
  explicit Backend(QObject *parent = nullptr, QString path = {});
  bool linked() const { return expiry.isActive(); }
  QStringList files() const;
  static bool copyOne(const QUrl &url, const QString &path);
  Q_INVOKABLE void refresh(bool launch = false);
  Q_INVOKABLE void showFolder();
  Q_INVOKABLE void stage(const QList<QUrl> &urls);
  Q_PROPERTY(QVariantMap profile MEMBER profile NOTIFY updated)
  Q_PROPERTY(QString setupError MEMBER setupError NOTIFY updated)
  Q_INVOKABLE void pair(const QString &name, const QString &host,
                        const QString &account, const QString &mac);
  Q_INVOKABLE void exportKit();
  void loadProfile();
  QVariantMap profile;
  QString setupError;
  QProcess enrollment, sync;
  QTimer automatic;
signals:
  void updated();
  void linkChanged();
  void changed();
  void contents();

private:
  QString folder, state = "checking";
  bool busy = false, failed = false, opening = false;
  QFileSystemWatcher watcher;
  QProcess probe;
  QTimer expiry, stale;
  QString root, operation, result;
  QProcess worker;
  void readState();
  QVariantMap cached;
  bool sandbox = false;
  void checkLink();
};
