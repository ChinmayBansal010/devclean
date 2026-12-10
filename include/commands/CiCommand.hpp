#pragma once

#include "commands/ICommand.hpp"

class CiCommand : public ICommand
{
public:
    int execute(const ParsedArgs& args) override;
};
