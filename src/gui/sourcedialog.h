#pragma once

#include <QDialog>
#include <QList>
#include <QString>

class QComboBox;
class QLabel;
class QListWidgetItem;
class QListWidget;

struct SourcePreset
{
    QString label;
    QString sources; // 空串 = 上游默认音源
};

namespace SourcePresets
{
QList<SourcePreset> all();
}

// 音源选择窗：复选框多选 + 拖动调整优先级 + 常用方案。
class SourceDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SourceDialog(const QString &currentSources, QWidget *parent = nullptr);
    QString sources() const;

private slots:
    void onPresetChanged(int index);
    void onItemChanged(QListWidgetItem *item);

private:
    void populate(const QStringList &selected);
    QStringList orderedSelection() const;
    void updateSummary();

    QListWidget *m_list = nullptr;
    QComboBox *m_preset = nullptr;
    QLabel *m_summary = nullptr;
    bool m_updating = false;
};
