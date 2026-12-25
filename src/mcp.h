#pragma once
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantMap>
class Mcp : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool classicAvailable READ classicAvailable CONSTANT)
  Q_PROPERTY(bool classic MEMBER classic NOTIFY updated)
  Q_PROPERTY(bool waiting MEMBER waiting NOTIFY updated)
  Q_PROPERTY(QVariantList items MEMBER items NOTIFY updated)
  Q_PROPERTY(QString message MEMBER message NOTIFY updated)
  Q_PROPERTY(QString picture MEMBER picture NOTIFY updated)
  Q_PROPERTY(QString config READ config NOTIFY updated)
  Q_PROPERTY(QVariantMap grants READ grants NOTIFY updated)
public:
  explicit Mcp(QObject *parent = nullptr);
  ~Mcp();
  bool classicAvailable() const;
  QString config() const;
  QVariantMap grants() const;
  Q_INVOKABLE void open(bool useClassic);
  Q_INVOKABLE void close();
  Q_INVOKABLE void copyConfig();
  Q_INVOKABLE void allow(bool operations, bool screen, bool input, bool power,
                         bool developer);
  Q_INVOKABLE void call(int index, const QString &arguments);
signals:
  void updated();

private:
  QString pairId() const;
  QString accessPath() const;
  QProcess client;
  QTimer refresh;
  bool classic = false, waiting = false;
  QString message, picture;
  QVariantList items;
};
