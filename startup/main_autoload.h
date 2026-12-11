/**************************************************************************/
/*  main_autoload.h                                                       */

#pragma once

class Stage;

// Creates the project's autoload nodes and adds them to the root of the stage.
// Autoloads that are singletons also become global constants in every script language.
void add_autoloads(Stage *in_stage);
