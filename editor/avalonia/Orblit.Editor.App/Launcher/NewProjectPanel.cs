using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Platform.Storage;
using Orblit.Editor.App.Shell;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Launcher;

/// <summary>The two steps of the New project dialog.</summary>
internal enum NewProjectStep
{
    Kind,
    Name,
}

/// <summary>
/// The New project dialog in two steps. The first picks what the project starts with. The second names it, and
/// More options holds the folder, a first script and Git, each with a line on what it does. Create writes the
/// project and raises Made with its folder. An empty name turns Create off and says why. A fault is said under the
/// name and nothing is written.
/// </summary>
internal sealed class NewProjectPanel : StackPanel
{
    static readonly (string Icon, string Name, string Line)[] s_starts =
    [
        ("Cube", "3D game", "An empty 3D scene with a camera view."),
        ("Layers", "2D game", "An empty 2D scene. Also good for menus."),
        ("Square", "Empty project", "No scene. Add your own later."),
    ];

    readonly Action<string> _initGit;
    readonly EditorSettings _settings;
    readonly TextBlock _stepWord = StartPage.Caps("Step 1 of 2");
    readonly Border _secondBar = Bar();
    readonly TextBox _name = new() { Text = "My game", PlaceholderText = "My game", Height = 52, FontSize = 17, Classes = { EditorTheme.Field, EditorTheme.Large } };
    readonly TextBlock _nameFault = Parts.FaultLine();
    readonly TextBlock _nameHelp = new() { FontSize = 13.5, Foreground = EditorBrushes.TextSoft, TextWrapping = TextWrapping.Wrap };
    readonly TextBox _folder = new() { FontFamily = EditorTheme.Mono, FontSize = 13, Classes = { EditorTheme.Field } };
    readonly Button _change = new() { Content = "Change…", Height = 40, Padding = new Thickness(14, 0), CornerRadius = new CornerRadius(12), Classes = { EditorTheme.TextButton } };
    readonly TextBlock _fault = Parts.FaultLine();
    readonly TemplateCard[] _cards;
    readonly Segments _script = new("C#", "Graph", "None");
    readonly ToggleSwitch _git = new() { IsChecked = true, OnContent = null, OffContent = null, MinWidth = 0, VerticalAlignment = VerticalAlignment.Center };
    readonly FlexRow _kinds = new() { Spacing = Gaps.Group };
    readonly StackPanel _named = new() { Spacing = 20, IsVisible = false };
    readonly TextBlock _kindWord = new() { FontSize = 14, FontWeight = FontWeight.SemiBold, VerticalAlignment = VerticalAlignment.Center };
    readonly Button _changeKind = new() { Content = new TextBlock { Text = "Change", TextDecorations = TextDecorations.Underline }, Foreground = EditorBrushes.AccentText, Classes = { EditorTheme.TextButton, EditorTheme.Ghost, EditorTheme.Small } };
    readonly Button _back = new() { Classes = { EditorTheme.TextButton }, Content = BackFace() };
    readonly Button _more = new() { Classes = { EditorTheme.TextButton, EditorTheme.Ghost } };
    // A layout transform turns the chevron into real bounds. A render transform would leave the box where it was.
    readonly LayoutTransformControl _chevron = new() { Child = new EditorIcon("Chevron") { Width = 16, Height = 16 } };
    readonly StackPanel _moreOptions = new() { Spacing = 20, Margin = new Thickness(0, 14, 0, 4), IsVisible = false };
    readonly HoverCard _nextTip = new("Next", "Goes on to the name. Your choice can change until the project is made.");
    readonly HoverCard _createTip = new("Create and open", "Makes the folder and its files, then opens the project.", "↵");
    NewProjectStep _step;
    string? _written;

    public NewProjectPanel(Action<string> initGit, EditorSettings settings)
    {
        _initGit = initGit;
        _settings = settings;
        _cards = [.. s_starts.Select(start => new TemplateCard { Content = TileFace(start.Icon, start.Name, start.Line), Classes = { EditorTheme.TextButton, EditorTheme.Card } })];
        AddCards();
        _cards[0].IsChecked = true;
        _nameFault.Text = "Give the project a name.";
        _nameFault.FontSize = 13.5;
        new HoverCard("Change…", "Picks where the project goes. It gets its own folder there, named after the project.").On(_change);
        new HoverCard("Back", "Goes back to the choice of start. What you typed stays.").On(_back);
        FillNamed();
        Spacing = 24;
        Children.AddRange([Progress(), _kinds, _named]);

        Dialog = new Dialog("What are you making?", "Pick a start. You can add anything else later.", this) { LeadButton = _back, CardWidth = 640 };
        _createTip.On(Dialog.MainButton);
        _createTip.SaysWhyOff(Dialog.MainButton, "Give the project a name first.");
        WireButtons();
        WireFields();
        WriteFolder(settings.ProjectsFolder());
        Go(NewProjectStep.Kind);
    }

    void AddCards()
    {
        foreach (var card in _cards)
        {
            card.Padding = new Thickness(18);
            card.CornerRadius = new CornerRadius(18);
            card.BorderThickness = new Thickness(2);
            card.VerticalContentAlignment = VerticalAlignment.Top;
            // The tick of the chosen tile follows its check.
            card.IsCheckedChanged += (_, _) =>
            {
                if (card.Content is Grid { Children: [_, Border tick] })
                {
                    tick.IsVisible = card.IsChecked == true;
                }
            };
            FlexRow.SetBasis(card, 160);
            FlexRow.SetGrow(card, true);
            _kinds.Children.Add(card);
        }
    }

    void WireButtons()
    {
        Dialog.MainButton.Click += (_, _) =>
        {
            if (_step == NewProjectStep.Kind)
            {
                Go(NewProjectStep.Name);
            }
            else
            {
                Create();
            }
        };
        _back.Click += (_, _) => Go(NewProjectStep.Kind);
        _changeKind.Click += (_, _) => Go(NewProjectStep.Kind);
        _more.Click += (_, _) => ShowMore(!_moreOptions.IsVisible);
        _change.Click += async (_, _) =>
        {
            if (await PickFolderAsync(this, "Choose where the project folder goes") is { } parent)
            {
                WriteFolder(HomeFolder.Shorten(parent));
            }
        };
    }

    void WireFields()
    {
        // TextChanged waits for a render, so the property is the one that fires at once.
        _name.PropertyChanged += (_, e) =>
        {
            if (e.Property == TextBox.TextProperty)
            {
                Named();
            }
        };
        _folder.PropertyChanged += (_, e) =>
        {
            if (e.Property == TextBox.TextProperty)
            {
                _nameHelp.Text = $"Saved in {_folder.Text}";
            }
        };
    }

    /// <summary>Raised with the new project's folder once its files are written.</summary>
    public event Action<string>? Made;

    internal Dialog Dialog { get; }

    internal NewProjectStep Step => _step;

    internal TextBox NameBox => _name;

    /// <summary>The line under the name that asks for one while it is empty.</summary>
    internal TextBlock NameFault => _nameFault;

    /// <summary>The line under the name that says where the project goes, while it has a name.</summary>
    internal TextBlock NameHelp => _nameHelp;

    internal TextBox FolderBox => _folder;

    internal Button ChangeButton => _change;

    internal TextBlock Fault => _fault;

    /// <summary>The cards for what the project starts with, in the order of <see cref="ProjectTemplate"/>.</summary>
    internal IReadOnlyList<RadioButton> TemplateCards => _cards;

    internal Segments ScriptChoice => _script;

    internal ToggleSwitch Git => _git;

    /// <summary>Next on the first step and Create and open on the second.</summary>
    internal Button MainButton => Dialog.MainButton;

    /// <summary>Goes back to the first step. It shows on the second.</summary>
    internal Button BackButton => _back;

    /// <summary>The link on the second step that goes back to the choice of start.</summary>
    internal Button ChangeKindButton => _changeKind;

    internal Button MoreButton => _more;

    /// <summary>The folder, the first script and Git. They show while More options is open.</summary>
    internal Control MoreOptions => _moreOptions;

    /// <summary>Opens the dialog on its first step with this template chosen, and no fault. A folder the dialog wrote moves to the folder Settings names.</summary>
    public void Start(ProjectTemplate template)
    {
        if (_folder.Text == _written)
        {
            WriteFolder(_settings.ProjectsFolder());
        }

        _cards[(int)template].IsChecked = true;
        _fault.IsVisible = false;
        ShowMore(false);
        Go(NewProjectStep.Kind);
        Dialog.Open();
    }

    /// <summary>The local folder chosen in the system's folder picker, or null when none is chosen.</summary>
    internal static async Task<string?> PickFolderAsync(Control owner, string title)
    {
        if (TopLevel.GetTopLevel(owner) is not { } top)
        {
            return null;
        }

        var picked = await top.StorageProvider.OpenFolderPickerAsync(new FolderPickerOpenOptions { Title = title });
        return picked.Count > 0 ? picked[0].TryGetLocalPath() : null;
    }

    static Border Bar() => new() { Width = 28, Height = 4, CornerRadius = new CornerRadius(2), Background = EditorBrushes.LineStrong };

    static StackPanel BackFace() => new()
    {
        Orientation = Orientation.Horizontal,
        Spacing = Gaps.Item,
        Children = { new EditorIcon("StepBack") { Width = 16, Height = 16 }, new TextBlock { Text = "Back", VerticalAlignment = VerticalAlignment.Center } },
    };

    // A choice drawn as a tile: its mark on a soft accent square, its name and what it starts with, and a tick on the chosen one.
    static Grid TileFace(string icon, string name, string line)
    {
        var mark = new EditorIcon(icon) { Width = 28, Height = 28 };
        TextElement.SetForeground(mark, EditorBrushes.Accent);
        var tick = new EditorIcon("Tick") { Width = 14, Height = 14 };
        TextElement.SetForeground(tick, EditorBrushes.OnAccent);
        var badge = new Border
        {
            Width = 24,
            Height = 24,
            CornerRadius = new CornerRadius(12),
            Background = EditorBrushes.Accent,
            HorizontalAlignment = HorizontalAlignment.Right,
            VerticalAlignment = VerticalAlignment.Top,
            // The design sets the tick 12 in from the edge, and the tile pads its words 18.
            Margin = new Thickness(0, -6, -6, 0),
            IsVisible = false,
            Child = tick,
        };
        var words = new StackPanel
        {
            Spacing = 14,
            Children =
            {
                new Border { Width = 52, Height = 52, CornerRadius = new CornerRadius(14), Background = EditorBrushes.AccentSoft, HorizontalAlignment = HorizontalAlignment.Left, Child = mark },
                new StackPanel
                {
                    Spacing = Gaps.Tight,
                    Children =
                    {
                        new TextBlock { Text = name, FontSize = 17, FontWeight = FontWeight.SemiBold, TextWrapping = TextWrapping.Wrap },
                        new TextBlock { Text = line, FontSize = 13.5, Foreground = EditorBrushes.TextSoft, TextWrapping = TextWrapping.Wrap },
                    },
                },
            },
        };
        return new Grid { Children = { words, badge } };
    }

    // The step number and its two bars: the first always lit, the second once the name is the step.
    StackPanel Progress()
    {
        var first = Bar();
        first.Background = EditorBrushes.Accent;
        return new StackPanel
        {
            Orientation = Orientation.Horizontal,
            Spacing = 10,
            Children = { _stepWord, new StackPanel { Orientation = Orientation.Horizontal, Spacing = Gaps.Tight, VerticalAlignment = VerticalAlignment.Center, Children = { first, _secondBar } } },
        };
    }

    // The second step: what the project starts with, the name, and the options kept behind More options.
    void FillNamed()
    {
        _changeKind.Padding = new Thickness(Gaps.Tight, 0);
        var starting = new StackPanel
        {
            Orientation = Orientation.Horizontal,
            Spacing = 10,
            Children = { new TextBlock { Text = "Starting with", FontSize = 14, Foreground = EditorBrushes.TextSoft, VerticalAlignment = VerticalAlignment.Center }, _kindWord, _changeKind },
        };
        var name = new StackPanel
        {
            Spacing = Gaps.Item,
            Children = { new TextBlock { Text = "Name", FontSize = 14, FontWeight = FontWeight.SemiBold }, _name, _nameFault, _nameHelp, _fault },
        };
        _more.HorizontalAlignment = HorizontalAlignment.Stretch;
        _more.HorizontalContentAlignment = HorizontalAlignment.Left;
        _more.Height = 44;
        _more.Padding = new Thickness(0);
        _more.FontSize = 15;
        _more.Content = new StackPanel
        {
            Orientation = Orientation.Horizontal,
            Spacing = 10,
            Children =
            {
                _chevron,
                new TextBlock { Text = "More options", VerticalAlignment = VerticalAlignment.Center },
                new TextBlock { Text = "Folder, first script and history", FontSize = 13.5, FontWeight = FontWeight.Normal, Foreground = EditorBrushes.TextDim, VerticalAlignment = VerticalAlignment.Center },
            },
        };
        _moreOptions.Children.AddRange([FolderRow(), ScriptRow(), GitRow()]);
        var more = new Border
        {
            BorderBrush = EditorBrushes.Line,
            BorderThickness = new Thickness(0, 1, 0, 0),
            Padding = new Thickness(0, 6, 0, 0),
            Child = new StackPanel { Children = { _more, _moreOptions } },
        };
        _named.Children.AddRange([starting, name, more]);
    }

    Grid FolderRow()
    {
        var label = new TextBlock { Text = "Folder", FontSize = 14, FontWeight = FontWeight.SemiBold, VerticalAlignment = VerticalAlignment.Center };
        Grid.SetColumn(_folder, 1);
        Grid.SetColumn(_change, 2);
        return new Grid { ColumnDefinitions = new ColumnDefinitions("Auto,*,Auto"), ColumnSpacing = Gaps.Group, Children = { label, _folder, _change } };
    }

    StackPanel ScriptRow() => new()
    {
        Spacing = Gaps.Item + 2,
        Children =
        {
            new TextBlock { Text = "First script", FontSize = 14, FontWeight = FontWeight.SemiBold },
            _script,
            new TextBlock { Text = "Graph joins steps with wires, no code needed. C# is written code. You can add the other later.", FontSize = 13.5, Foreground = EditorBrushes.TextSoft, TextWrapping = TextWrapping.Wrap },
        },
    };

    // The switch sits at the right of the words that say what it does.
    DockPanel GitRow()
    {
        DockPanel.SetDock(_git, Dock.Right);
        var needs = $"Lets you go back to any saved point. Needs Git on this {(OperatingSystem.IsMacOS() ? "Mac" : "computer")}.";
        var words = new StackPanel
        {
            Spacing = Gaps.Joined,
            Children =
            {
                new TextBlock { Text = "Keep a history with Git", FontSize = 14, FontWeight = FontWeight.SemiBold },
                new TextBlock { Text = needs, FontSize = 13.5, Foreground = EditorBrushes.TextSoft, TextWrapping = TextWrapping.Wrap },
            },
        };
        return new DockPanel { Children = { _git, words } };
    }

    void ShowMore(bool open)
    {
        _moreOptions.IsVisible = open;
        _chevron.LayoutTransform = open ? new RotateTransform(90) : null;
    }

    // Shows one step: its words, its bars and the buttons that fit it. Create is off until the name is given.
    void Go(NewProjectStep step)
    {
        _step = step;
        var naming = step == NewProjectStep.Name;
        _kinds.IsVisible = !naming;
        _named.IsVisible = naming;
        _stepWord.Text = $"STEP {(naming ? 2 : 1)} OF 2";
        _secondBar.Background = naming ? EditorBrushes.Accent : EditorBrushes.LineStrong;
        Dialog.Title = naming ? "Name it" : "What are you making?";
        Dialog.Why.Text = naming ? "Makes a folder with everything a game needs." : "Pick a start. You can add anything else later.";
        _back.IsVisible = naming;
        Dialog.CancelButton.IsVisible = !naming;
        Dialog.MainButton.Content = naming ? Parts.Keyed("Create and open", "↵") : Next();
        ToolTip.SetTip(Dialog.MainButton, naming ? _createTip : _nextTip);
        _kindWord.Text = s_starts[Array.FindIndex(_cards, card => card.IsChecked == true)].Name;
        Named();
        if (naming)
        {
            _name.Focus();
            _name.SelectAll();
        }
    }

    static StackPanel Next() => new()
    {
        Orientation = Orientation.Horizontal,
        Spacing = Gaps.Item,
        Children = { new TextBlock { Text = "Next", VerticalAlignment = VerticalAlignment.Center }, new EditorIcon("StepArrow") { Width = 16, Height = 16 } },
    };

    // A folder typed by hand is the user's choice, so only the folder the dialog wrote follows the name. Create waits
    // for a name. The folder is checked as Create writes it, since only the disk can say.
    void Named()
    {
        if (_folder.Text == _written)
        {
            WriteFolder(Path.GetDirectoryName(_folder.Text ?? "") ?? "");
        }

        var named = (_name.Text ?? "").Trim().Length > 0;
        _name.Classes.Set(EditorTheme.Bad, !named);
        _nameFault.IsVisible = !named;
        _nameHelp.IsVisible = named;
        Dialog.MainButton.IsEnabled = _step == NewProjectStep.Kind || named;
    }

    // Puts the project's own folder in this parent, named after the project.
    void WriteFolder(string parent)
    {
        _written = Path.Combine(parent, HomeFolder.Slug(_name.Text ?? ""));
        _folder.Text = _written;
    }

    void Create()
    {
        try
        {
            var project = new NewProject(_name.Text ?? "", HomeFolder.Expand((_folder.Text ?? "").Trim()))
            {
                Template = (ProjectTemplate)Array.FindIndex(_cards, card => card.IsChecked == true),
                Script = (FirstScript)_script.SelectedIndex,
                Git = _git.IsChecked == true,
            };
            project.Make(_initGit);
            Dialog.Close();
            Made?.Invoke(project.Folder);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException)
        {
            _fault.Text = error.Message;
            _fault.FontSize = 13.5;
            _fault.IsVisible = true;
            // The folder is the usual cause, so it shows.
            ShowMore(true);
        }
    }

    // A radio choice drawn as a worded button, so the tiles share one look and a check moves between them.
    sealed class TemplateCard : RadioButton
    {
        protected override Type StyleKeyOverride => typeof(Button);
    }
}
