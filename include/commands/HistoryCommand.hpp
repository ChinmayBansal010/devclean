#pragma once

#include "commands/ICommand.hpp"

class HistoryCommand : public ICommand
{
public:
    int execute(const ParsedArgs& args) override;
};
