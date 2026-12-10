#include "gui/GuiFormat.hpp"

#include "utils/Formatter.hpp"

namespace DevCleanGui {

QString formatBytes(uint64_t value)
{
    return QString::fromStdString(Formatter::formatBytes(value));
}

}
