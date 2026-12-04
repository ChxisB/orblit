using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Controls.Presenters;
using Avalonia.Controls.Primitives;
using Avalonia.Controls.Templates;
using Avalonia.Data;
using Avalonia.Data.Converters;
using Avalonia.Input;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Styling;
using Avalonia.Themes.Fluent;
using Avalonia.VisualTree;
using Orblit.Editor.App.Shell;

namespace Orblit.Editor.App.Theme;

/// <summary>
/// The base theme with the editor's colors, font and shape laid over it. Every control in the shell takes
/// its look from here, so none of them sets a colour of its own.
/// </summary>
internal sealed class EditorTheme : Styles
{
    internal const string FontFolder = "avares://Orblit.Editor.App/Assets/Fonts/";

    /// <summary>The face for words.</summary>
    internal static readonly FontFamily Font = new(FontFolder + "#Geist");

    /// <summary>The face for values a reader compares by column: numbers, code and log lines.</summary>
    internal static readonly FontFamily Mono = new(FontFolder + "#Geist Mono");

    internal const double FontSize = 13;

    internal const double RowHeight = 26;

    internal const double RowIndent = 16;

    /// <summary>How far a lit row stands in from each side of its tree or list.</summary>
    internal const double RowInset = Gaps.Tight;

    /// <summary>Pixels the theme leaves before the content of a tree row, more than the reference draws.</summary>
    internal const double RowOverhang = 15;

    const double ArrowShift = 7;

    // The board's room round the rows of a menu. It sits between the 4 and 8 pixel gaps.
    const double MenuInset = 6;

    /// <summary>The small radius: a row, a menu item, a small button.</summary>
    internal static readonly CornerRadius Corners = new(8);

    /// <summary>The radius of a button or a field.</summary>
    internal static readonly CornerRadius ControlCorners = new(10);

    /// <summary>The class that makes a border an island: a panel on the ground with a fine edge and round corners.</summary>
    internal const string Island = "island";

    internal static readonly CornerRadius IslandCorners = new(18);

    /// <summary>The corners of a menu or a flyout.</summary>
    internal static readonly CornerRadius PopoverCorners = new(14);

    /// <summary>The corners of a dialog, the roundest thing in the editor.</summary>
    internal static readonly CornerRadius DialogCorners = new(20);

    /// <summary>Height of a worded button.</summary>
    internal const double ButtonHeight = 36;

    /// <summary>Height of a small worded button and a small field.</summary>
    internal const double SmallHeight = 30;

    /// <summary>Height of a segment inside a segmented choice.</summary>
    internal const double SegmentHeight = 30;

    /// <summary>Height of a field.</summary>
    internal const double FieldHeight = 38;

    /// <summary>Height of a large button and a large field, as the launcher draws them.</summary>
    internal const double LargeHeight = 48;

    /// <summary>The class of a box of a panel menu's map: one place a panel can go.</summary>
    internal const string MapBox = "mapBox";

    /// <summary>The class of the menu item that holds the map, which takes no highlight of its own.</summary>
    internal const string MapItem = "mapItem";

    /// <summary>The class of a worded button: an edge round a clear fill. The classes after it change its kind or size.</summary>
    internal const string TextButton = "text";

    /// <summary>A button on a lifted fill, for the second choice beside a primary one.</summary>
    internal const string Secondary = "secondary";

    /// <summary>The one main action of a dialog or a toast, in the accent.</summary>
    internal const string Primary = "primary";

    /// <summary>A quiet action with no fill or edge, such as Cancel.</summary>
    internal const string Ghost = "ghost";

    /// <summary>An action that drops work, such as Close without saving.</summary>
    internal const string Danger = "danger";

    /// <summary>The smaller worded button a toast or a row holds.</summary>
    internal const string Small = "small";

    /// <summary>The taller button and field of the launcher and its dialogs.</summary>
    internal const string Large = "large";

    /// <summary>A tall worded button that holds an icon and two lines, such as a root in New Scene. A checked one is the choice.</summary>
    internal const string Card = "card";

    /// <summary>A small ghost button inside a segmented choice. A checked one is lifted and edged.</summary>
    internal const string Segment = "segment";

    /// <summary>The class of a list whose rows read as tree rows: as high, as round and as far in from each side.</summary>
    internal const string Rows = "rows";

    /// <summary>A text box or a list box drawn as the editor's field, with a ring while it has the keys.</summary>
    internal const string Field = "field";

    /// <summary>A field whose value cannot be used. It rings red until the value changes.</summary>
    internal const string Bad = "bad";

    /// <summary>A text box with no fill or border in any state, for a search line that its card frames.</summary>
    internal const string Bare = "bare";

    /// <summary>A flyout whose card sets its own room, so the presenter adds no padding and no width limit.</summary>
    internal const string Flush = "flush";

    /// <summary>A menu of tall single-line rows, such as the menu on a project card in the launcher.</summary>
    internal const string Tall = "tall";

    /// <summary>A panel whose parts read as one control, such as a button and its drop-down, so they sit closer.</summary>
    internal const string Joined = "joined";

    // Fluent resource key and the colour that replaces it. A list of cases, so it is data. A method, so each build
    // reads the palette in use.
    static (string Key, Color Color)[] BrushOverrides() =>
    [
        ("ButtonBackground", Colors.Transparent),
        ("ButtonBackgroundPointerOver", EditorColors.Hover),
        ("ButtonBackgroundPressed", EditorColors.Field),
        ("ButtonBackgroundDisabled", Colors.Transparent),
        ("ButtonBorderBrush", Colors.Transparent),
        ("ButtonBorderBrushPointerOver", Colors.Transparent),
        ("ButtonBorderBrushPressed", Colors.Transparent),
        ("ButtonBorderBrushDisabled", Colors.Transparent),
        ("ButtonForeground", EditorColors.Text),
        ("ButtonForegroundPointerOver", EditorColors.Text),
        ("ButtonForegroundPressed", EditorColors.Text),
        ("ButtonForegroundDisabled", EditorColors.Disabled),
        ("ToggleButtonBackground", Colors.Transparent),
        ("ToggleButtonBackgroundPointerOver", EditorColors.Hover),
        ("ToggleButtonBackgroundPressed", EditorColors.Field),
        ("ToggleButtonBackgroundDisabled", Colors.Transparent),
        ("ToggleButtonBackgroundChecked", EditorColors.AccentSoft),
        ("ToggleButtonBackgroundCheckedPointerOver", EditorColors.AccentSoft),
        ("ToggleButtonBackgroundCheckedPressed", EditorColors.Field),
        ("ToggleButtonBackgroundCheckedDisabled", Colors.Transparent),
        ("ToggleButtonBorderBrush", Colors.Transparent),
        ("ToggleButtonBorderBrushPointerOver", Colors.Transparent),
        ("ToggleButtonBorderBrushPressed", Colors.Transparent),
        ("ToggleButtonBorderBrushDisabled", Colors.Transparent),
        ("ToggleButtonBorderBrushChecked", Colors.Transparent),
        ("ToggleButtonBorderBrushCheckedPointerOver", Colors.Transparent),
        ("ToggleButtonBorderBrushCheckedPressed", Colors.Transparent),
        ("ToggleButtonBorderBrushCheckedDisabled", Colors.Transparent),
        ("ToggleButtonForeground", EditorColors.Text),
        ("ToggleButtonForegroundPointerOver", EditorColors.Text),
        ("ToggleButtonForegroundPressed", EditorColors.Text),
        ("ToggleButtonForegroundDisabled", EditorColors.Disabled),
        ("ToggleButtonForegroundChecked", EditorColors.Accent),
        ("ToggleButtonForegroundCheckedPointerOver", EditorColors.Accent),
        ("ToggleButtonForegroundCheckedPressed", EditorColors.Accent),
        ("ToggleButtonForegroundCheckedDisabled", EditorColors.Disabled),
        ("TextControlBackground", EditorColors.Field),
        ("TextControlBackgroundPointerOver", EditorColors.Field),
        ("TextControlBackgroundFocused", EditorColors.Field),
        ("TextControlBackgroundDisabled", EditorColors.Field),
        ("TextControlBorderBrush", EditorColors.ControlEdge),
        ("TextControlBorderBrushPointerOver", EditorColors.TextDim),
        ("TextControlBorderBrushFocused", EditorColors.Accent),
        ("TextControlBorderBrushDisabled", EditorColors.LineStrong),
        ("TextControlForeground", EditorColors.Text),
        ("TextControlForegroundPointerOver", EditorColors.Text),
        ("TextControlForegroundFocused", EditorColors.Text),
        ("TextControlForegroundDisabled", EditorColors.Disabled),
        ("TextControlPlaceholderForeground", EditorColors.TextDim),
        ("TextControlPlaceholderForegroundPointerOver", EditorColors.TextDim),
        ("TextControlPlaceholderForegroundFocused", EditorColors.TextDim),
        ("TextControlPlaceholderForegroundDisabled", EditorColors.Disabled),
        ("ComboBoxBackground", EditorColors.Field),
        ("ComboBoxBackgroundPointerOver", EditorColors.Field),
        ("ComboBoxBackgroundPressed", EditorColors.Field),
        ("ComboBoxBackgroundDisabled", EditorColors.Field),
        ("ComboBoxBorderBrush", EditorColors.ControlEdge),
        ("ComboBoxBorderBrushPointerOver", EditorColors.TextDim),
        ("ComboBoxBorderBrushPressed", EditorColors.Accent),
        ("ComboBoxBorderBrushDisabled", EditorColors.LineStrong),
        ("ComboBoxForeground", EditorColors.Text),
        ("ComboBoxForegroundDisabled", EditorColors.Disabled),
        ("ComboBoxDropDownBackground", EditorColors.Popover),
        ("ComboBoxDropDownBorderBrush", EditorColors.LineStrong),
        ("ComboBoxItemBackgroundPointerOver", EditorColors.Hover),
        ("ComboBoxItemBackgroundSelected", EditorColors.AccentSoft),
        ("ComboBoxItemBackgroundSelectedPointerOver", EditorColors.AccentSoft),
        ("ComboBoxItemForeground", EditorColors.Text),
        ("ComboBoxItemForegroundPointerOver", EditorColors.Text),
        ("ComboBoxItemForegroundSelected", EditorColors.Text),
        ("ComboBoxItemForegroundSelectedPointerOver", EditorColors.Text),
        ("TreeViewItemBackground", Colors.Transparent),
        ("TreeViewItemBackgroundPointerOver", Colors.Transparent),
        ("TreeViewItemBackgroundPressed", Colors.Transparent),
        ("TreeViewItemBackgroundSelected", Colors.Transparent),
        ("TreeViewItemBackgroundSelectedPointerOver", Colors.Transparent),
        ("TreeViewItemBackgroundSelectedPressed", Colors.Transparent),
        ("TreeViewItemBorderBrush", Colors.Transparent),
        ("TreeViewItemBorderBrushPointerOver", Colors.Transparent),
        ("TreeViewItemBorderBrushPressed", Colors.Transparent),
        ("TreeViewItemBorderBrushSelected", Colors.Transparent),
        ("TreeViewItemBorderBrushSelectedPointerOver", Colors.Transparent),
        ("TreeViewItemBorderBrushSelectedPressed", Colors.Transparent),
        ("TreeViewItemForeground", EditorColors.Text),
        ("TreeViewItemForegroundPointerOver", EditorColors.Text),
        ("TreeViewItemForegroundPressed", EditorColors.Text),
        ("TreeViewItemForegroundSelected", Colors.White),
        ("TreeViewItemForegroundSelectedPointerOver", Colors.White),
        ("TreeViewItemForegroundSelectedPressed", Colors.White),
        // A list lights its rows as a tree does.
        ("SystemControlHighlightListLowBrush", EditorColors.Hover),
        ("SystemControlHighlightListMediumBrush", EditorColors.Hover),
        ("SystemControlHighlightListAccentLowBrush", EditorColors.AccentSoft),
        ("SystemControlHighlightListAccentMediumBrush", EditorColors.AccentSoft),
        ("SystemControlHighlightListAccentHighBrush", EditorColors.AccentSoft),
        ("MenuFlyoutPresenterBackground", EditorColors.Popover),
        ("MenuFlyoutPresenterBorderBrush", EditorColors.LineStrong),
        ("MenuFlyoutItemBackground", Colors.Transparent),
        ("MenuFlyoutItemBackgroundPointerOver", EditorColors.Lifted),
        ("MenuFlyoutItemBackgroundPressed", EditorColors.Lifted),
        ("MenuFlyoutItemForeground", EditorColors.Text),
        ("MenuFlyoutItemForegroundPointerOver", EditorColors.Text),
        ("MenuFlyoutItemForegroundPressed", EditorColors.Text),
        ("MenuFlyoutItemForegroundDisabled", EditorColors.Disabled),
        ("FlyoutPresenterBackground", EditorColors.Popover),
        ("FlyoutBorderThemeBrush", EditorColors.LineStrong),
        ("ToolTipBackground", EditorColors.Raised),
        ("ToolTipBorderBrush", EditorColors.LineStrong),
        ("ToolTipForeground", EditorColors.Text),
        ("ScrollBarTrackFill", Colors.Transparent),
        ("ScrollBarTrackFillPointerOver", Colors.Transparent),
        ("ScrollBarTrackStroke", Colors.Transparent),
        ("ScrollBarTrackStrokePointerOver", Colors.Transparent),
        ("ScrollBarThumbFillPointerOver", EditorColors.Disabled),
        ("ScrollBarThumbFillPressed", EditorColors.TextDim),
        ("ToggleSwitchFillOff", EditorColors.Lifted),
        ("ToggleSwitchFillOffPointerOver", EditorColors.Lifted),
        ("ToggleSwitchFillOffPressed", EditorColors.Lifted),
        ("ToggleSwitchFillOn", EditorColors.Accent),
        ("ToggleSwitchFillOnPointerOver", EditorColors.AccentLit),
        ("ToggleSwitchFillOnPressed", EditorColors.AccentPressed),
        ("ToggleSwitchKnobFillOff", EditorColors.TextSoft),
        ("ToggleSwitchKnobFillOffPointerOver", EditorColors.TextSoft),
        ("ToggleSwitchKnobFillOffPressed", EditorColors.TextSoft),
        ("ToggleSwitchKnobFillOn", EditorColors.OnAccent),
        ("ToggleSwitchKnobFillOnPointerOver", EditorColors.OnAccent),
        ("ToggleSwitchKnobFillOnPressed", EditorColors.OnAccent),
        ("ToggleSwitchStrokeOff", EditorColors.ControlEdge),
        ("ToggleSwitchStrokeOffPointerOver", EditorColors.ControlEdge),
        ("ToggleSwitchStrokeOffPressed", EditorColors.ControlEdge),
        ("ToggleSwitchStrokeOn", EditorColors.Accent),
        ("ToggleSwitchStrokeOnPointerOver", EditorColors.AccentLit),
        ("ToggleSwitchStrokeOnPressed", EditorColors.AccentPressed),
    ];

    public EditorTheme()
    {
        // The theme resolves its own accent before any parent resource, so the palette is the one place to set it.
        Add(new FluentTheme { Palettes = { [ThemeVariant.Dark] = new ColorPaletteResources { Accent = EditorColors.Accent } } });
        Resources = Overrides();
        // The theme gives the arrow a 36 pixel box with margins that no style can change. A negative margin
        // on the arrow brings it back to 10. A row does the same for its icon.
        Add(new Style(x => x.OfType<TreeViewItem>().Template().Name("PART_ExpandCollapseChevron"))
        {
            Setters =
            {
                new Setter(Layoutable.MarginProperty, new Thickness(-ArrowShift, 0, ArrowShift, 0)),
                new Setter(TemplatedControl.TemplateProperty, new FuncControlTemplate<ToggleButton>((button, _) => Arrow(button))),
            },
        });
        Add(new Style(x => x.OfType<ListBox>().Class(Rows).Descendant().OfType<ListBoxItem>())
        {
            Setters =
            {
                new Setter(Layoutable.HeightProperty, RowHeight),
                new Setter(Layoutable.MinHeightProperty, 0.0),
                new Setter(Layoutable.MarginProperty, new Thickness(RowInset, 0)),
                new Setter(TemplatedControl.PaddingProperty, new Thickness(Gaps.Item, 0)),
                new Setter(TemplatedControl.CornerRadiusProperty, Corners),
                // A bare name would sit at the top of the row.
                new Setter(ContentControl.VerticalContentAlignmentProperty, VerticalAlignment.Center),
            },
        });
        // Clipped, so a viewport or a row highlight inside follows the round corners.
        Add(new Style(x => x.Is<Border>().Class(Island))
        {
            Setters =
            {
                new Setter(Border.BackgroundProperty, EditorBrushes.Panel),
                new Setter(Border.BorderBrushProperty, EditorBrushes.Line),
                new Setter(Border.BorderThicknessProperty, new Thickness(1)),
                new Setter(Border.CornerRadiusProperty, IslandCorners),
                new Setter(Visual.ClipToBoundsProperty, true),
            },
        });
        Add(new Style(x => x.OfType<Window>())
        {
            Setters =
            {
                new Setter(TemplatedControl.BackgroundProperty, EditorBrushes.Window),
                new Setter(TemplatedControl.ForegroundProperty, EditorBrushes.Text),
            },
        });
        AddRange(PopoverStyles());
        AddRange(MapStyles());
        AddRange(ButtonStyles());
        AddRange(FieldStyles());
    }

    static ResourceDictionary Overrides()
    {
        var overrides = new ResourceDictionary
        {
            ["ContentControlThemeFontFamily"] = Font,
            ["ControlContentThemeFontSize"] = FontSize,
            ["ControlCornerRadius"] = Corners,
            ["TreeViewItemMinHeight"] = RowHeight,
            ["TreeViewItemIndent"] = RowIndent,
            ["ScrollBarThumbBackgroundColor"] = EditorColors.Lifted,
            // The base theme puts 4 pixels over and under the rows of a menu. The menu's own inset is the only gap.
            ["MenuFlyoutScrollerMargin"] = new Thickness(0),
        };
        foreach (var (key, color) in BrushOverrides())
        {
            overrides[key] = new SolidColorBrush(color);
        }

        return overrides;
    }

    // A menu is a popover: a 6 pixel inset round rows that have round corners of their own, 2 pixels apart. A
    // flyout holds a form, so it keeps the base theme's room inside and takes only the popover's corners.
    static Style[] PopoverStyles() =>
    [
        new(x => Selectors.Or(x.OfType<MenuFlyoutPresenter>(), x.OfType<ContextMenu>()))
        {
            Setters =
            {
                new Setter(TemplatedControl.CornerRadiusProperty, PopoverCorners),
                new Setter(TemplatedControl.PaddingProperty, new Thickness(MenuInset)),
                new Setter(ItemsControl.ItemsPanelProperty, new FuncTemplate<Panel?>(() => new StackPanel { Spacing = Gaps.Joined })),
            },
        },
        new(x => x.OfType<MenuItem>())
        {
            Setters =
            {
                // A floor, not a height, so an item with a note under its name grows to hold it.
                new Setter(Layoutable.MinHeightProperty, 34.0),
                new Setter(TemplatedControl.PaddingProperty, new Thickness(10, 6)),
                new Setter(TemplatedControl.CornerRadiusProperty, Corners),
            },
        },
        new(x => x.OfType<ContextMenu>().Class(Tall).Descendant().OfType<MenuItem>())
        {
            Setters =
            {
                new Setter(Layoutable.MinHeightProperty, 40.0),
                new Setter(TemplatedControl.PaddingProperty, new Thickness(Gaps.Group, 0)),
                new Setter(TemplatedControl.CornerRadiusProperty, ControlCorners),
                new Setter(TemplatedControl.FontSizeProperty, 14.0),
            },
        },
        new(x => x.OfType<FlyoutPresenter>()) { Setters = { new Setter(TemplatedControl.CornerRadiusProperty, PopoverCorners) } },
        new(x => x.OfType<FlyoutPresenter>().Class(Flush))
        {
            Setters =
            {
                new Setter(TemplatedControl.PaddingProperty, new Thickness(0)),
                // The theme caps a flyout at 456, which cuts a card that is wider.
                new Setter(Layoutable.MaxWidthProperty, double.PositiveInfinity),
            },
        },
        // The menus of a bar are header tabs, so they take the tab height and a softer name.
        new(x => x.Is<Menu>().Child().Is<MenuItem>())
        {
            Setters =
            {
                new Setter(Layoutable.HeightProperty, 26.0),
                new Setter(Layoutable.MinHeightProperty, 0.0),
                new Setter(TemplatedControl.ForegroundProperty, EditorBrushes.TextSoft),
                new Setter(TemplatedControl.FontWeightProperty, FontWeight.Medium),
            },
        },
    ];

    // The theme repaints a button's presenter when it is hovered, pressed or off, so each state paints it here. The
    // lit box is off and keeps its light, so its row comes last.
    static IEnumerable<Style> MapStyles()
    {
        static Selector Box(Selector? x) => x.OfType<Button>().Class(MapBox);
        static Style Paint(Func<Selector?, Selector> state, IBrush fill, IBrush edge) => new(x => Face(state(x)))
        {
            Setters = { new Setter(ContentPresenter.BackgroundProperty, fill), new Setter(ContentPresenter.BorderBrushProperty, edge) },
        };

        yield return new Style(x => Box(x))
        {
            Setters =
            {
                new Setter(TemplatedControl.PaddingProperty, new Thickness(0)),
                new Setter(TemplatedControl.BorderThicknessProperty, new Thickness(1)),
                new Setter(TemplatedControl.CornerRadiusProperty, new CornerRadius(4)),
                new Setter(ContentControl.HorizontalContentAlignmentProperty, HorizontalAlignment.Stretch),
                new Setter(ContentControl.VerticalContentAlignmentProperty, VerticalAlignment.Stretch),
                new Setter(InputElement.CursorProperty, new Cursor(StandardCursorType.Hand)),
            },
        };
        yield return Paint(x => Box(x), EditorBrushes.GuideLit, EditorBrushes.LineStrong);
        yield return Paint(x => Box(x).Class(":pointerover"), EditorBrushes.AccentSoft, EditorBrushes.Accent);
        yield return Paint(x => Box(x).Class(":focus-visible"), EditorBrushes.AccentSoft, EditorBrushes.Accent);
        yield return Paint(x => Box(x).Class(":disabled"), EditorBrushes.Lifted, EditorBrushes.Line);
        yield return Paint(x => Box(x).Class(PanelMap.Here), EditorBrushes.Accent, EditorBrushes.Accent);
        yield return new Style(x => x.OfType<MenuItem>().Class(MapItem).Template().OfType<Border>().Name("PART_LayoutRoot"))
        {
            Setters = { new Setter(Border.BackgroundProperty, Brushes.Transparent) },
        };
    }

    // One kind of worded button: its resting look, the look under the pointer and the fill while pressed.
    sealed record ButtonKind(string Name, IBrush Fill, IBrush Edge, IBrush Text, IBrush LitFill, IBrush LitEdge, IBrush Pressed, IBrush LitText);

    // A list of cases, so it is data. Later rows win over the first, which every kind also carries.
    static readonly ButtonKind[] ButtonKinds =
    [
        new(TextButton, Brushes.Transparent, EditorBrushes.LineStrong, EditorBrushes.Text, EditorBrushes.Raised, EditorBrushes.ControlEdgeLit, EditorBrushes.Lifted, EditorBrushes.Text),
        new(Secondary, EditorBrushes.Lifted, EditorBrushes.LineStrong, EditorBrushes.Text, EditorBrushes.LiftedLit, EditorBrushes.LineStrong, EditorBrushes.Lifted, EditorBrushes.Text),
        new(Primary, EditorBrushes.Accent, EditorBrushes.Accent, EditorBrushes.OnAccent, EditorBrushes.AccentLit, EditorBrushes.AccentLit, EditorBrushes.AccentPressed, EditorBrushes.OnAccent),
        new(Ghost, Brushes.Transparent, Brushes.Transparent, EditorBrushes.TextSoft, EditorBrushes.Raised, Brushes.Transparent, EditorBrushes.Lifted, EditorBrushes.Text),
        new(Danger, Brushes.Transparent, EditorBrushes.FaultEdge, EditorBrushes.FaultText, EditorBrushes.FaultSoft, EditorBrushes.Fault, EditorBrushes.FaultSoft, EditorBrushes.FaultText),
    ];

    static Selector Face(Selector x) => x.Template().OfType<ContentPresenter>().Name("PART_ContentPresenter");

    static Style Repaint(Func<Selector?, Selector> state, IBrush fill, IBrush edge, IBrush text) => new(x => Face(state(x)))
    {
        Setters =
        {
            new Setter(ContentPresenter.BackgroundProperty, fill),
            new Setter(ContentPresenter.BorderBrushProperty, edge),
            new Setter(ContentPresenter.ForegroundProperty, text),
        },
    };

    // The base theme paints a hovered, pressed or off button on its template part from its own resources, which would
    // turn the accent gray. So each kind repaints its own states. The base theme's own rows come after the kinds.
    static IEnumerable<Style> ButtonStyles()
    {
        yield return new Style(x => x.OfType<Button>().Class(TextButton))
        {
            Setters =
            {
                new Setter(Layoutable.HeightProperty, ButtonHeight),
                new Setter(TemplatedControl.PaddingProperty, new Thickness(14, 0)),
                new Setter(TemplatedControl.CornerRadiusProperty, ControlCorners),
                new Setter(TemplatedControl.BorderThicknessProperty, new Thickness(1)),
                new Setter(TemplatedControl.FontWeightProperty, FontWeight.Medium),
                // A bare word would stretch to the full height and draw at the top.
                new Setter(ContentControl.VerticalContentAlignmentProperty, VerticalAlignment.Center),
                new Setter(ContentControl.HorizontalContentAlignmentProperty, HorizontalAlignment.Center),
            },
        };
        foreach (var kind in ButtonKinds)
        {
            // A selector that names one class twice matches nothing, so the first kind names it once.
            Selector Of(Selector? x) => kind.Name == TextButton ? x.OfType<Button>().Class(TextButton) : x.OfType<Button>().Class(TextButton).Class(kind.Name);
            yield return new Style(x => Of(x))
            {
                Setters =
                {
                    new Setter(TemplatedControl.BackgroundProperty, kind.Fill),
                    new Setter(TemplatedControl.BorderBrushProperty, kind.Edge),
                    new Setter(TemplatedControl.ForegroundProperty, kind.Text),
                },
            };
            yield return Repaint(x => Of(x).Class(":pointerover"), kind.LitFill, kind.LitEdge, kind.LitText);
            yield return Repaint(x => Of(x).Class(":pressed"), kind.Pressed, kind.LitEdge, kind.LitText);
            // The design dims the whole button and keeps its shape, so an off button has the kind's own paint.
            yield return Repaint(x => Of(x).Class(":disabled"), kind.Fill, kind.Edge, kind.Text);
        }

        yield return new Style(x => x.OfType<Button>().Class(TextButton).Class(":disabled")) { Setters = { new Setter(Visual.OpacityProperty, 0.4) } };
        yield return new Style(x => x.OfType<Button>().Class(Primary)) { Setters = { new Setter(TemplatedControl.FontWeightProperty, FontWeight.SemiBold) } };
        yield return new Style(x => x.OfType<Button>().Class(TextButton).Class(Small))
        {
            Setters =
            {
                new Setter(Layoutable.HeightProperty, SmallHeight),
                new Setter(TemplatedControl.PaddingProperty, new Thickness(Gaps.Item, 0)),
                new Setter(TemplatedControl.FontSizeProperty, 12.0),
                new Setter(TemplatedControl.CornerRadiusProperty, Corners),
            },
        };
        yield return new Style(x => x.OfType<Button>().Class(TextButton).Class(Large))
        {
            Setters =
            {
                new Setter(Layoutable.HeightProperty, LargeHeight),
                new Setter(TemplatedControl.PaddingProperty, new Thickness(16, 0)),
                new Setter(TemplatedControl.FontSizeProperty, 15.0),
                new Setter(TemplatedControl.CornerRadiusProperty, PopoverCorners),
            },
        };
        yield return new Style(x => x.OfType<Button>().Class(TextButton).Class(Card))
        {
            Setters =
            {
                new Setter(Layoutable.HeightProperty, double.NaN),
                new Setter(TemplatedControl.PaddingProperty, new Thickness(Gaps.Group)),
                new Setter(Layoutable.HorizontalAlignmentProperty, HorizontalAlignment.Stretch),
                new Setter(ContentControl.HorizontalContentAlignmentProperty, HorizontalAlignment.Left),
                new Setter(TemplatedControl.FontWeightProperty, FontWeight.Normal),
            },
        };
        // A chosen card is lifted and edged in the accent. After the kinds, so a hovered choice keeps its edge.
        yield return new Style(x => x.OfType<Button>().Class(Card).Class(":checked"))
        {
            Setters = { new Setter(TemplatedControl.BackgroundProperty, EditorBrushes.Lifted), new Setter(TemplatedControl.BorderBrushProperty, EditorBrushes.Accent) },
        };
        yield return Repaint(x => x.OfType<Button>().Class(Card).Class(":checked"), EditorBrushes.Lifted, EditorBrushes.Accent, EditorBrushes.Text);
        // After Small, so the segment's own height wins.
        yield return new Style(x => x.OfType<Button>().Class(TextButton).Class(Segment))
        {
            Setters =
            {
                new Setter(Layoutable.HeightProperty, SegmentHeight),
                new Setter(TemplatedControl.PaddingProperty, new Thickness(Gaps.Group, 0)),
            },
        };
        yield return new Style(x => x.OfType<Button>().Class(Segment).Class(":checked"))
        {
            Setters = { new Setter(TemplatedControl.BackgroundProperty, EditorBrushes.Lifted), new Setter(TemplatedControl.BorderBrushProperty, EditorBrushes.ControlEdge), new Setter(TemplatedControl.ForegroundProperty, EditorBrushes.Text) },
        };
        yield return Repaint(x => x.OfType<Button>().Class(Segment).Class(":checked"), EditorBrushes.Lifted, EditorBrushes.ControlEdge, EditorBrushes.Text);
    }

    // A 3 pixel ring with no blur, as the design draws round a field.
    static BoxShadows Ring(Color color) => new(new BoxShadow { Spread = 3, Color = color });

    // The editor's field. The ring sits on the template's border, which the base theme colors by state, so the
    // fault comes after focus and wins while both hold.
    static IEnumerable<Style> FieldStyles()
    {
        yield return new Style(x => x.OfType<TextBox>().Class(Field))
        {
            Setters =
            {
                new Setter(Layoutable.HeightProperty, FieldHeight),
                new Setter(Layoutable.MinHeightProperty, 0.0),
                new Setter(TemplatedControl.PaddingProperty, new Thickness(12, 0)),
                new Setter(TemplatedControl.CornerRadiusProperty, ControlCorners),
                new Setter(TextBox.VerticalContentAlignmentProperty, VerticalAlignment.Center),
            },
        };
        yield return new Style(x => x.OfType<ComboBox>().Class(Field))
        {
            Setters =
            {
                new Setter(Layoutable.HeightProperty, FieldHeight),
                new Setter(Layoutable.MinHeightProperty, 0.0),
                new Setter(TemplatedControl.PaddingProperty, new Thickness(12, 0, 0, 0)),
                new Setter(TemplatedControl.CornerRadiusProperty, ControlCorners),
                new Setter(Layoutable.HorizontalAlignmentProperty, HorizontalAlignment.Stretch),
            },
        };
        // The small field sits in a panel row, so it is shorter and rounder less.
        yield return new Style(x => x.OfType<TextBox>().Class(Field).Class(Small))
        {
            Setters =
            {
                new Setter(Layoutable.HeightProperty, SmallHeight + 2),
                new Setter(TemplatedControl.CornerRadiusProperty, Corners),
                new Setter(TemplatedControl.FontSizeProperty, 12.0),
            },
        };
        yield return new Style(x => x.OfType<TextBox>().Class(Field).Class(Large))
        {
            Setters =
            {
                new Setter(Layoutable.HeightProperty, LargeHeight),
                new Setter(TemplatedControl.CornerRadiusProperty, PopoverCorners),
                new Setter(TemplatedControl.FontSizeProperty, 15.0),
            },
        };
        yield return new Style(x => x.OfType<TextBox>().Class(Field).Class(":focus").Template().OfType<Border>().Name("PART_BorderElement"))
        {
            Setters = { new Setter(Border.BoxShadowProperty, Ring(EditorColors.AccentRing)) },
        };
        yield return new Style(x => x.OfType<TextBox>().Class(Bare).Template().OfType<Border>().Name("PART_BorderElement"))
        {
            Setters = { new Setter(Border.BackgroundProperty, Brushes.Transparent), new Setter(Border.BorderThicknessProperty, new Thickness(0)) },
        };
        yield return new Style(x => x.OfType<TextBox>().Class(Field).Class(Bad).Template().OfType<Border>().Name("PART_BorderElement"))
        {
            Setters = { new Setter(Border.BorderBrushProperty, EditorBrushes.Fault), new Setter(Border.BoxShadowProperty, Ring(EditorColors.FaultSoft)) },
        };
    }

    // The theme draws a thin, wide chevron. The reference draws its own 12 pixel arrow icons.
    static Border Arrow(ToggleButton button)
    {
        var right = new EditorIcon("GuiTreeArrowRight") { Width = 12, Height = 12 };
        var down = new EditorIcon("GuiTreeArrowDown") { Width = 12, Height = 12 };
        void Point()
        {
            down.IsVisible = button.IsChecked == true;
            right.IsVisible = !down.IsVisible;
        }

        button.PropertyChanged += (_, e) =>
        {
            if (e.Property == ToggleButton.IsCheckedProperty)
            {
                Point();
            }
        };
        Point();
        return new Border { Background = Brushes.Transparent, Child = new Grid { Children = { right, down } } };
    }

    static Application? s_app;
    static EditorTheme? s_theme;

    static EditorTheme() => Palette.Changed += Restyle;

    /// <summary>Makes the application dark and applies the theme, as the editor and its tests both need.</summary>
    internal static void Apply(Application app)
    {
        app.RequestedThemeVariant = ThemeVariant.Dark;
        if (s_app is not null && s_theme is not null)
        {
            s_app.Styles.Remove(s_theme);
        }

        s_app = app;
        s_theme = new EditorTheme();
        app.Styles.Add(s_theme);
    }

    // The theme holds colors and shadows as values, so a new palette needs a new theme. One swap in place restyles
    // the tree once. The windows draw again, because a control that paints from a stored brush is not told.
    static void Restyle()
    {
        if (s_app is null || s_theme is null)
        {
            return;
        }

        var at = s_app.Styles.IndexOf(s_theme);
        s_theme = new EditorTheme();
        s_app.Styles[at] = s_theme;
        if (s_app.ApplicationLifetime is IClassicDesktopStyleApplicationLifetime desktop)
        {
            foreach (var visual in desktop.Windows.SelectMany(window => window.GetSelfAndVisualDescendants()))
            {
                visual.InvalidateVisual();
            }
        }
    }
}
