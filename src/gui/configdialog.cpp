#include "gui/configdialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QVBoxLayout>

ConfigDialog::ConfigDialog(const ServerConfig &cfg, QWidget *parent)
    : QDialog(parent), m_cfg(cfg)
{
    setWindowTitle(tr("服务器配置"));
    setMinimumWidth(360);

    auto *form = new QFormLayout;
    m_host = new QLineEdit(m_cfg.host, this);
    m_port = new QSpinBox(this);
    m_port->setRange(1, 65535);
    m_port->setValue(m_cfg.port);
    m_httpsPort = new QSpinBox(this);
    m_httpsPort->setRange(0, 65535);
    m_httpsPort->setValue(m_cfg.httpsPort);
    m_httpsPort->setSpecialValueText(tr("不启用"));
    m_sources = new QLineEdit(m_cfg.sources, this);
    m_sources->setToolTip(tr("空格分隔，如: netease kuwo migu"));
    m_follow = new QCheckBox(tr("按音源顺序匹配"), this);
    m_follow->setChecked(m_cfg.followSourceOrder);
    m_strict = new QCheckBox(tr("严格模式"), this);
    m_strict->setChecked(m_cfg.strict);

    form->addRow(tr("监听地址"), m_host);
    form->addRow(tr("HTTP 端口"), m_port);
    form->addRow(tr("HTTPS 端口"), m_httpsPort);
    form->addRow(tr("音源"), m_sources);
    form->addRow(m_follow);
    form->addRow(m_strict);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &ConfigDialog::apply);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(buttons);
}

void ConfigDialog::apply()
{
    m_cfg.host = m_host->text().trimmed();
    if (m_cfg.host.isEmpty())
        m_cfg.host = QStringLiteral("127.0.0.1");
    m_cfg.port = quint16(m_port->value());
    m_cfg.httpsPort = quint16(m_httpsPort->value());
    m_cfg.sources = m_sources->text().trimmed();
    m_cfg.followSourceOrder = m_follow->isChecked();
    m_cfg.strict = m_strict->isChecked();
    accept();
}
