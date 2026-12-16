#include "gui/sourcedialog.h"

#include <QAbstractItemModel>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QVBoxLayout>

#include "core/config.h"

namespace
{
QString sourceDisplayName(const QString &name)
{
    if (name == QLatin1String("qq"))
        return QStringLiteral("qq  ·  QQ 音乐");
    if (name == QLatin1String("kugou"))
        return QStringLiteral("kugou  ·  酷狗音乐");
    if (name == QLatin1String("kuwo"))
        return QStringLiteral("kuwo  ·  酷我音乐");
    if (name == QLatin1String("bodian"))
        return QStringLiteral("bodian  ·  波点音乐");
    if (name == QLatin1String("migu"))
        return QStringLiteral("migu  ·  咪咕音乐");
    if (name == QLatin1String("joox"))
        return QStringLiteral("joox  ·  JOOX");
    if (name == QLatin1String("youtube"))
        return QStringLiteral("youtube  ·  YouTube");
    if (name == QLatin1String("youtubedl"))
        return QStringLiteral("youtubedl  ·  youtube-dl（需外部命令）");
    if (name == QLatin1String("ytdlp"))
        return QStringLiteral("ytdlp  ·  yt-dlp（需外部命令）");
    if (name == QLatin1String("bilibili"))
        return QStringLiteral("bilibili  ·  哔哩哔哩");
    if (name == QLatin1String("bilivideo"))
        return QStringLiteral("bilivideo  ·  哔哩哔哩视频");
    if (name == QLatin1String("pyncmd"))
        return QStringLiteral("pyncmd  ·  pyncmd");
    return name;
}

bool executableExists(const QString &name)
{
#ifdef Q_OS_WIN
    const QStringList candidates { name + QStringLiteral(".exe"), name + QStringLiteral(".cmd"),
                                   name + QStringLiteral(".bat"), name };
#else
    const QStringList candidates { name };
#endif
    const QDir appDir(QCoreApplication::applicationDirPath());
    for (const QString &candidate : candidates) {
        if (QFileInfo::exists(appDir.filePath(candidate)))
            return true;
    }
    return !QStandardPaths::findExecutable(name).isEmpty();
}

QStringList tokensOf(const QString &sources)
{
    ServerConfig cfg;
    cfg.sources = sources;
    return cfg.parsedSources();
}
} // namespace

namespace SourcePresets
{
QList<SourcePreset> all()
{
    return {
        { QStringLiteral("上游默认（kugou · bodian · migu · ytdlp）"), QString() },
        { QStringLiteral("常用多源（qq · kugou · kuwo · migu）"), QStringLiteral("qq kugou kuwo migu") },
        { QStringLiteral("仅 kuwo（酷我）"), QStringLiteral("kuwo") },
        { QStringLiteral("仅 kugou（酷狗）"), QStringLiteral("kugou") },
        { QStringLiteral("仅 qq（QQ 音乐）"), QStringLiteral("qq") },
        { QStringLiteral("仅 migu（咪咕）"), QStringLiteral("migu") },
        { QStringLiteral("仅 bodian（波点）"), QStringLiteral("bodian") },
    };
}
} // namespace SourcePresets

SourceDialog::SourceDialog(const QString &currentSources, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("选择音源"));
    setMinimumSize(460, 520);

    auto *lay = new QVBoxLayout(this);
    lay->setSpacing(10);

    auto *hint = new QLabel(
        tr("勾选要启用的音源，拖动条目调整优先级（越靠前越优先）；全部不勾选 = 使用上游默认音源。"),
        this);
    hint->setWordWrap(true);
    lay->addWidget(hint);

    auto *presetRow = new QHBoxLayout;
    presetRow->addWidget(new QLabel(tr("常用方案："), this));
    m_preset = new QComboBox(this);
    m_preset->addItem(tr("自定义（在下方手动选择/排序）"));
    const QList<SourcePreset> presets = SourcePresets::all();
    for (const SourcePreset &preset : presets)
        m_preset->addItem(preset.label);
    presetRow->addWidget(m_preset, 1);
    lay->addLayout(presetRow);

    m_list = new QListWidget(this);
    m_list->setDragDropMode(QAbstractItemView::InternalMove);
    m_list->setDefaultDropAction(Qt::MoveAction);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setAlternatingRowColors(true);
    lay->addWidget(m_list, 1);

    m_summary = new QLabel(this);
    m_summary->setWordWrap(true);
    lay->addWidget(m_summary);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    if (QPushButton *ok = buttons->button(QDialogButtonBox::Ok))
        ok->setText(tr("应用"));
    if (QPushButton *cancel = buttons->button(QDialogButtonBox::Cancel))
        cancel->setText(tr("取消"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    lay->addWidget(buttons);

    const QStringList initial = tokensOf(currentSources);
    populate(initial);
    updateSummary();

    const QString normalized = initial.join(QLatin1Char(' '));
    int matchIndex = 0;
    for (int i = 0; i < presets.size(); ++i) {
        if (tokensOf(presets.at(i).sources).join(QLatin1Char(' ')) == normalized) {
            matchIndex = i + 1; // 0 是“自定义”
            break;
        }
    }
    {
        const QSignalBlocker blocker(m_preset);
        m_preset->setCurrentIndex(matchIndex);
    }

    connect(m_preset, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SourceDialog::onPresetChanged);
    connect(m_list, &QListWidget::itemChanged, this, &SourceDialog::onItemChanged);
    connect(m_list->model(), &QAbstractItemModel::rowsMoved, this, [this]() {
        if (m_updating)
            return;
        if (m_preset->currentIndex() != 0) {
            const QSignalBlocker blocker(m_preset);
            m_preset->setCurrentIndex(0);
        }
        updateSummary();
    });
}

void SourceDialog::populate(const QStringList &selected)
{
    const QSignalBlocker blocker(m_list);
    m_list->clear();

    QStringList order;
    for (const QString &name : selected) {
        if (ServerConfig::validSources().contains(name) && !order.contains(name))
            order << name;
    }
    for (const QString &name : ServerConfig::validSources()) {
        if (!order.contains(name))
            order << name;
    }

    const bool hasYtDlp = executableExists(QStringLiteral("yt-dlp"));
    const bool hasYouTubeDl = executableExists(QStringLiteral("youtube-dl"));
    for (const QString &name : order) {
        QString text = sourceDisplayName(name);
        if (name == QLatin1String("ytdlp") && !hasYtDlp)
            text += tr("  ·  未检测到 yt-dlp，可能不可用");
        else if (name == QLatin1String("youtubedl") && !hasYouTubeDl)
            text += tr("  ·  未检测到 youtube-dl，可能不可用");
        auto *item = new QListWidgetItem(text, m_list);
        item->setData(Qt::UserRole, name);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsDragEnabled);
        item->setCheckState(selected.contains(name) ? Qt::Checked : Qt::Unchecked);
    }
}

QStringList SourceDialog::orderedSelection() const
{
    QStringList picked;
    for (int i = 0; i < m_list->count(); ++i) {
        const QListWidgetItem *item = m_list->item(i);
        if (item->checkState() == Qt::Checked)
            picked << item->data(Qt::UserRole).toString();
    }
    return picked;
}

QString SourceDialog::sources() const
{
    return orderedSelection().join(QLatin1Char(' '));
}

void SourceDialog::onPresetChanged(int index)
{
    if (m_updating || index <= 0)
        return;
    const QList<SourcePreset> presets = SourcePresets::all();
    if (index - 1 >= presets.size())
        return;
    m_updating = true;
    populate(tokensOf(presets.at(index - 1).sources));
    m_updating = false;
    updateSummary();
}

void SourceDialog::onItemChanged(QListWidgetItem *item)
{
    Q_UNUSED(item)
    if (m_updating)
        return;
    if (m_preset->currentIndex() != 0) {
        const QSignalBlocker blocker(m_preset);
        m_preset->setCurrentIndex(0);
    }
    updateSummary();
}

void SourceDialog::updateSummary()
{
    const QStringList picked = orderedSelection();
    if (picked.isEmpty()) {
        m_summary->setText(tr("当前选择：上游默认（kugou · bodian · migu · ytdlp）"));
        return;
    }
    QString text = tr("当前选择（按优先级）：%1（共 %2 个）")
                       .arg(picked.join(QStringLiteral(" → ")))
                       .arg(picked.size());
    if (picked.contains(QStringLiteral("ytdlp")) && !executableExists(QStringLiteral("yt-dlp")))
        text += tr("\n注意：未检测到 yt-dlp，ytdlp 音源可能无法工作。");
    if (picked.contains(QStringLiteral("youtubedl")) && !executableExists(QStringLiteral("youtube-dl")))
        text += tr("\n注意：未检测到 youtube-dl，youtubedl 音源可能无法工作。");
    m_summary->setText(text);
}
