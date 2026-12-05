using Avalonia;
using Avalonia.Automation;
using Avalonia.Controls;
using Avalonia.Controls.Documents;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Media;
using Orblit.Editor.App.Theme;

namespace Orblit.Editor.App.Shell;

/// <summary>
/// The sheet the header's Menu button opens: a search box over a column of menu names and the items of the lit one.
/// It reads the window's menu bar each time it opens, so a name, a tick or a dim item is as the bar has it.
/// A pick closes the sheet and then runs the item, and Escape steps out of a submenu or closes. It waits hidden until <see cref="Open"/>.
/// </summary>
internal sealed class MenuSheet : Border
{
    const double CardWidth = 640;
    const double NavWidth = 168;
    const double SearchHeight = 44;
    const double RowHeight = 40;
    const double BodyHeight = 380;

    readonly Func<NativeMenu?> _bar;
    readonly TextBox _search = new() { PlaceholderText = "Search the menu", FontSize = 14, Padding = new Thickness(0), MinHeight = 0, VerticalAlignment = VerticalAlignment.Center, Classes = { EditorTheme.Bare } };
    readonly StackPanel _nav = new() { Spacing = Gaps.Joined };
    readonly StackPanel _items = new() { Spacing = Gaps.Joined };
    readonly List<NativeMenuItem> _shown = [];
    NativeMenuItem? _lit;
    NativeMenuItem? _inside;

    public MenuSheet(Func<NativeMenu?> bar)
    {
        _bar = bar;
        Card = new Border
        {
            Width = CardWidth,
            Margin = new Thickness(0, 64, 0, 0),
            HorizontalAlignment = HorizontalAlignment.Center,
            VerticalAlignment = VerticalAlignment.Top,
            Background = EditorBrushes.Popover,
            BorderBrush = EditorBrushes.LineStrong,
            BorderThickness = new Thickness(1),
            CornerRadius = EditorTheme.DialogCorners,
            ClipToBounds = true,
            BoxShadow = BoxShadows.Parse("0 20 50 0 #8C000000, 0 2 6 0 #59000000"),
            Child = new StackPanel { Children = { SearchRow(), Body() } },
        };
        AutomationProperties.SetName(Card, "Menu");
        // The veil takes the clicks outside the card, so one of them can close it.
        Background = EditorBrushes.Veil;
        IsVisible = false;
        Child = Card;
        _search.PropertyChanged += (_, e) =>
        {
            if (e.Property == TextBox.TextProperty)
            {
                Render();
            }
        };
        AddHandler(KeyDownEvent, OnKey, RoutingStrategies.Tunnel);
        PointerPressed += (_, e) =>
        {
            if (e.Source == this)
            {
                Close();
            }
        };
    }

    internal Border Card { get; }

    internal TextBox SearchBox => _search;

    /// <summary>The name of each menu in the column, in order.</summary>
    internal IEnumerable<Button> NavButtons => _nav.Children.OfType<Button>();

    /// <summary>The button of each item the list shows now, in order.</summary>
    internal IEnumerable<Button> ItemButtons => _items.Children.OfType<Button>();

    /// <summary>The name of the menu the column has lit.</summary>
    internal string? LitMenu => _lit?.Header;

    /// <summary>Shows the sheet on the menu with this name, or on the first one.</summary>
    public void Open(string? menu = null)
    {
        var menus = _bar()?.Items.OfType<NativeMenuItem>().Where(item => item.Menu is not null).ToList() ?? [];
        _nav.Children.Clear();
        foreach (var item in menus)
        {
            _nav.Children.Add(NavButton(item));
        }

        _search.Text = "";
        Light(menus.FirstOrDefault(item => item.Header == menu) ?? menus.FirstOrDefault());
        IsVisible = true;
        // A sheet shown for the first time has no template until a layout pass, and a control outside the tree takes no focus.
        UpdateLayout();
        _search.Focus();
    }

    public void Close() => IsVisible = false;

    Control SearchRow()
    {
        var icon = new EditorIcon("Lens") { Width = 17, Height = 17, Margin = new Thickness(0, 0, Gaps.Item, 0), VerticalAlignment = VerticalAlignment.Center };
        TextElement.SetForeground(icon, EditorBrushes.TextDim);
        var escape = Parts.Kbd("esc");
        escape.Margin = new Thickness(Gaps.Item, 0, 0, 0);
        DockPanel.SetDock(icon, Dock.Left);
        DockPanel.SetDock(escape, Dock.Right);
        return new Border
        {
            Height = SearchHeight,
            Padding = new Thickness(Gaps.Dialog, 0),
            BorderBrush = EditorBrushes.Line,
            BorderThickness = new Thickness(0, 0, 0, 1),
            Child = new DockPanel { Children = { icon, escape, _search } },
        };
    }

    Control Body()
    {
        var nav = new Border
        {
            Width = NavWidth,
            Padding = new Thickness(Gaps.Item),
            BorderBrush = EditorBrushes.Line,
            BorderThickness = new Thickness(0, 0, 1, 0),
            Child = _nav,
        };
        var list = new ScrollViewer { Padding = new Thickness(Gaps.Item), Content = _items };
        Grid.SetColumn(list, 1);
        return new Grid { Height = BodyHeight, ColumnDefinitions = new ColumnDefinitions($"{NavWidth},*"), Children = { nav, list } };
    }

    Button NavButton(NativeMenuItem menu)
    {
        var button = new Button
        {
            Height = EditorTheme.ButtonHeight,
            Padding = new Thickness(Gaps.Group, 0),
            CornerRadius = new CornerRadius(9),
            Classes = { EditorTheme.TextButton, EditorTheme.Ghost },
            HorizontalAlignment = HorizontalAlignment.Stretch,
            HorizontalContentAlignment = HorizontalAlignment.Left,
            Content = new TextBlock { Text = menu.Header, FontWeight = FontWeight.Medium },
        };
        button.Click += (_, _) =>
        {
            _search.Text = "";
            Light(menu);
        };
        return button;
    }

    void Light(NativeMenuItem? menu)
    {
        _lit = menu;
        _inside = null;
        foreach (var button in NavButtons)
        {
            // A local fill would keep the hover look off, so an unlit name gives its fill back to the style.
            if (((TextBlock)button.Content!).Text == menu?.Header)
            {
                button.Background = EditorBrushes.Lifted;
            }
            else
            {
                button.ClearValue(BackgroundProperty);
            }
        }

        Render();
    }

    void Render()
    {
        _items.Children.Clear();
        _shown.Clear();
        var query = (_search.Text ?? "").Trim();
        if (query != "")
        {
            Found(query);
        }
        else if (_inside is not null)
        {
            _items.Children.Add(BackButton(_inside));
            Listing(_inside.Menu!);
        }
        else if (_lit?.Menu is { } menu)
        {
            Listing(menu);
        }
    }

    void Listing(NativeMenu menu)
    {
        foreach (var entry in menu.Items)
        {
            if (entry is NativeMenuItem item)
            {
                _items.Children.Add(Row(item));
                // A menu to step into has no command, so Enter skips it.
                if (item.Menu is null)
                {
                    _shown.Add(item);
                }
            }
            else
            {
                _items.Children.Add(new Border { Height = 1, Margin = new Thickness(Gaps.Item, Gaps.Tight), Background = EditorBrushes.Line });
            }
        }
    }

    // A match is an item of any menu whose name or engine name holds the query, under the name of its menu.
    void Found(string query)
    {
        foreach (var menu in _bar()?.Items.OfType<NativeMenuItem>() ?? [])
        {
            var hits = Leaves(menu.Menu).Where(item => Holds(item, query)).ToList();
            if (hits.Count == 0)
            {
                continue;
            }

            _items.Children.Add(Picker.Heading(menu.Header ?? ""));
            foreach (var item in hits)
            {
                _items.Children.Add(Row(item));
                _shown.Add(item);
            }
        }

        if (_shown.Count == 0)
        {
            _items.Children.Add(new TextBlock { Text = "Nothing matches. Try fewer letters.", FontSize = 12, Foreground = EditorBrushes.TextDim, Margin = new Thickness(Gaps.Item) });
        }
    }

    static IEnumerable<NativeMenuItem> Leaves(NativeMenu? menu) =>
        menu?.Items.OfType<NativeMenuItem>().SelectMany(item => item.Menu is null ? [item] : Leaves(item.Menu)) ?? [];

    static bool Holds(NativeMenuItem item, string query) =>
        (item.Header ?? "").Contains(query, StringComparison.OrdinalIgnoreCase) || (EditorMenu.EngineOf(item) ?? "").Contains(query, StringComparison.OrdinalIgnoreCase);

    Button BackButton(NativeMenuItem inside)
    {
        var back = new Button
        {
            Height = EditorTheme.ButtonHeight,
            Padding = new Thickness(Gaps.Group, 0),
            CornerRadius = new CornerRadius(9),
            Classes = { EditorTheme.TextButton, EditorTheme.Ghost },
            HorizontalAlignment = HorizontalAlignment.Stretch,
            HorizontalContentAlignment = HorizontalAlignment.Left,
            Content = new TextBlock { Text = $"‹  {_lit?.Header}  /  {inside.Header}", FontWeight = FontWeight.Medium, Foreground = EditorBrushes.TextSoft },
        };
        back.Click += (_, _) =>
        {
            _inside = null;
            Render();
        };
        return back;
    }

    // Each row is as tall as a card menu's item. Its name, note and engine name sit left, and its key or a chevron right.
    Button Row(NativeMenuItem item)
    {
        var tick = new EditorIcon("Tick") { Width = 14, Height = 14, Margin = new Thickness(0, 0, Gaps.Item, 0), VerticalAlignment = VerticalAlignment.Center, Opacity = item.IsChecked ? 1 : 0 };
        TextElement.SetForeground(tick, EditorBrushes.Accent);
        tick.IsVisible = item.ToggleType == MenuItemToggleType.CheckBox;
        var right = item.Menu is not null
            ? new TextBlock { Text = "›", FontSize = 16, Foreground = EditorBrushes.TextDim, VerticalAlignment = VerticalAlignment.Center }
            : new TextBlock { Text = item.Gesture is { } gesture ? Parts.KeyText(gesture) : "", FontFamily = EditorTheme.Mono, FontSize = 11.5, Foreground = EditorBrushes.TextDim, VerticalAlignment = VerticalAlignment.Center };
        DockPanel.SetDock(tick, Dock.Left);
        DockPanel.SetDock(right, Dock.Right);
        var words = Parts.Noted(item.Header ?? "", EditorMenu.NoteOf(item), EditorMenu.EngineOf(item));
        words.VerticalAlignment = VerticalAlignment.Center;
        var button = new Button
        {
            MinHeight = RowHeight,
            Padding = new Thickness(Gaps.Group, Gaps.Item),
            CornerRadius = new CornerRadius(10),
            Classes = { EditorTheme.TextButton, EditorTheme.Ghost },
            HorizontalAlignment = HorizontalAlignment.Stretch,
            HorizontalContentAlignment = HorizontalAlignment.Stretch,
            VerticalContentAlignment = VerticalAlignment.Center,
            IsEnabled = item.IsEnabled,
            Content = new DockPanel { Children = { tick, right, words } },
        };
        button.Click += (_, _) => Pick(item);
        return button;
    }

    void Pick(NativeMenuItem item)
    {
        if (item.Menu is not null)
        {
            _inside = item;
            Render();
            return;
        }

        // The sheet goes first, so an item that opens a dialog does not leave it under the sheet's veil.
        Close();
        item.Command?.Execute(null);
    }

    // The box keeps the caret on the arrows, so the sheet takes its keys on the way down.
    // shortcut: Enter runs the first enabled match and the arrows do not walk the list. Add a lit row when keyboard-only use asks for it.
    void OnKey(object? sender, KeyEventArgs e)
    {
        switch (e.Key)
        {
            case Key.Enter when (_search.Text ?? "").Trim() != "" && _shown.Find(item => item.IsEnabled) is { } first:
                Pick(first);
                break;
            case Key.Escape when _inside is not null && (_search.Text ?? "") == "":
                _inside = null;
                Render();
                break;
            case Key.Escape:
                Close();
                break;
            default:
                return;
        }

        e.Handled = true;
    }
}
