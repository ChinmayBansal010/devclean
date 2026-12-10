#pragma once

#include "commands/ICommand.hpp"

class ProfileCommand : public ICommand
{
public:
    int execute(const ParsedArgs& args) override;
};
