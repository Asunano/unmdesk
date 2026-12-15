#pragma once

#include <QDialog>
#include <QLineEdit>
#include <QSpinBox>
#include <QCheckBox>
#include "core/config.h"

// server 启动参数配置窗。保存写入 QSettings 并同步到 ServerManager。
class ConfigDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ConfigDialog(const ServerConfig &cfg, QWidget *parent = nullptr);
    ServerConfig config() const { return m_cfg; }

private slots:
    void apply();

private:
    ServerConfig m_cfg;
    QLineEdit *m_host;
    QSpinBox *m_port;
    QSpinBox *m_httpsPort;
    QLineEdit *m_sources;
    QCheckBox *m_follow;
    QCheckBox *m_strict;
};
