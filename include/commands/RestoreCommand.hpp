#pragma once

#include "commands/ICommand.hpp"

class RestoreCommand : public ICommand
{
public:
    int execute(const ParsedArgs& args) override;
};
