using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.LogicalTree;
using Orblit.Editor.App.Ai;
using Orblit.Editor.App.Launcher;
using Orblit.Editor.App.Shell;

namespace Orblit.Editor.App.Tests.Ai;

public sealed class AiKeysPaneTests : IDisposable
{
    const string Original = "config_version=5\n\n[application]\n\nconfig/name=\"Cube\"\n";

    static readonly AiProvider Claude = AiProvider.Find("claude");
    static readonly AiProvider Gemini = AiProvider.Find("gemini");

    readonly string _folder = Directory.CreateTempSubdirectory("ai-keys-pane").FullName;

    public AiKeysPaneTests() => File.WriteAllText(ProjectFile, Original);

    public void Dispose() => Directory.Delete(_folder, true);

    string ProjectFile => Path.Combine(_folder, "project.orblit");

    string SettingsFile => Path.Combine(_folder, "editor_settings.cfg");

    AiKeysPane Pane(Func<string, string?>? environment = null) =>
        new(new AiSettings(new EditorSettings(SettingsFile), environment ?? (_ => null)), new AiChoice(_folder));

    AiSettings Saved() => new(new EditorSettings(SettingsFile), _ => null);

    static void Enter(TextBox box) => box.RaiseEvent(new KeyEventArgs { RoutedEvent = InputElement.KeyDownEvent, Key = Key.Enter });

    static void Leave(TextBox box) => box.RaiseEvent(new FocusChangedEventArgs(InputElement.LostFocusEvent));

    static void Type(TextBox box, string text) => box.Text = text;

    [Fact]
    public void A_new_pane_shows_the_projects_choice_and_writes_nothing()
    {
        UiThread.Run(() =>
        {
            var pane = Pane();

            Assert.Equal(0, pane.Provider.SelectedIndex);
            Assert.Equal(Claude.DefaultModel, pane.Model.Text);
            Assert.Equal(Original, File.ReadAllText(ProjectFile));
            Assert.False(File.Exists(SettingsFile));
            Assert.Equal("", pane.Note);
            Assert.Null(pane.Fault);
        });
    }

    [Fact]
    public void Every_key_box_shows_dots_until_Show_is_ticked()
    {
        UiThread.Run(() =>
        {
            Saved().SetKey(Claude, "sk-ant-123");
            var pane = Pane();

            var box = pane.KeyBox(Claude);
            var show = pane.View.GetLogicalDescendants().OfType<CheckBox>().First();

            Assert.Equal('•', box.PasswordChar);
            Assert.False(box.RevealPassword);
            Assert.Equal("sk-ant-123", box.Text);

            show.IsChecked = true;

            Assert.True(box.RevealPassword);
            Assert.All(AiProvider.All, provider => Assert.Equal('•', pane.KeyBox(provider).PasswordChar));
        });
    }

    [Fact]
    public void A_typed_key_is_kept_on_Enter_in_the_per_user_file_and_never_in_the_project()
    {
        UiThread.Run(() =>
        {
            var pane = Pane();

            Type(pane.KeyBox(Claude), " sk-ant-123 ");
            Enter(pane.KeyBox(Claude));

            Assert.Equal("sk-ant-123", Saved().StoredKey(Claude));
            Assert.Equal("sk-ant-123", pane.KeyBox(Claude).Text);
            Assert.Equal("Claude key saved on this computer.", pane.Note);
            Assert.Equal(Original, File.ReadAllText(ProjectFile));
        });
    }

    [Fact]
    public void A_typed_key_is_kept_when_the_box_loses_focus()
    {
        UiThread.Run(() =>
        {
            var pane = Pane();

            Type(pane.KeyBox(Gemini), "g-456");
            Leave(pane.KeyBox(Gemini));

            Assert.Equal("g-456", Saved().StoredKey(Gemini));
        });
    }

    [Fact]
    public void Leaving_a_box_that_did_not_change_writes_nothing()
    {
        UiThread.Run(() =>
        {
            var pane = Pane();

            Leave(pane.KeyBox(Claude));
            Leave(pane.Model);

            Assert.False(File.Exists(SettingsFile));
            Assert.Equal(Original, File.ReadAllText(ProjectFile));
            Assert.Equal("", pane.Note);
        });
    }

    [Fact]
    public void Clear_takes_the_key_away_and_leaves_the_others()
    {
        UiThread.Run(() =>
        {
            var pane = Pane();
            Type(pane.KeyBox(Claude), "sk-ant-123");
            Enter(pane.KeyBox(Claude));
            Type(pane.KeyBox(Gemini), "g-456");
            Enter(pane.KeyBox(Gemini));

            var clear = pane.View.GetLogicalDescendants().OfType<Button>().First(button => (string?)button.Content == "Clear");
            clear.RaiseEvent(new Avalonia.Interactivity.RoutedEventArgs(Button.ClickEvent));

            Assert.Equal("", Saved().StoredKey(Claude));
            Assert.Equal("", pane.KeyBox(Claude).Text);
            Assert.Equal("g-456", Saved().StoredKey(Gemini));
            Assert.DoesNotContain("sk-ant-123", File.ReadAllText(SettingsFile));
        });
    }

    [Fact]
    public void An_empty_box_says_where_its_key_comes_from()
    {
        UiThread.Run(() =>
        {
            var pane = Pane(name => name == "ANTHROPIC_API_KEY" ? "from-env" : null);

            Assert.Equal("Using ANTHROPIC_API_KEY", pane.KeyBox(Claude).PlaceholderText);
            Assert.Equal("", pane.KeyBox(Claude).Text);
            Assert.Equal("Paste a key", pane.KeyBox(Gemini).PlaceholderText);
        });
    }

    [Fact]
    public void Saving_a_key_does_not_copy_the_variable_into_the_file()
    {
        UiThread.Run(() =>
        {
            var pane = Pane(_ => "from-env");

            Type(pane.KeyBox(Gemini), "g-456");
            Enter(pane.KeyBox(Gemini));

            Assert.DoesNotContain("from-env", File.ReadAllText(SettingsFile));
            Assert.Equal("", Saved().StoredKey(Claude));
        });
    }

    [Fact]
    public void Picking_a_service_writes_it_to_the_project_and_shows_that_services_model()
    {
        UiThread.Run(() =>
        {
            var pane = Pane();

            pane.Provider.SelectedIndex = 1;

            Assert.Equal(Gemini, new AiChoice(_folder).Provider());
            Assert.Equal(Gemini.DefaultModel, pane.Model.Text);
            Assert.Equal("Service saved.", pane.Note);
            Assert.Equal(1, Pane().Provider.SelectedIndex);
        });
    }

    [Fact]
    public void A_model_is_written_only_when_it_differs_and_an_empty_one_gives_the_default()
    {
        UiThread.Run(() =>
        {
            var pane = Pane();

            Type(pane.Model, Claude.DefaultModel);
            Enter(pane.Model);

            Assert.Equal(Original, File.ReadAllText(ProjectFile));

            Type(pane.Model, " claude-custom ");
            Enter(pane.Model);

            Assert.Equal("claude-custom", new AiChoice(_folder).Model(Claude));
            Assert.Equal("Model saved.", pane.Note);

            Type(pane.Model, "");
            Leave(pane.Model);

            Assert.Equal(Claude.DefaultModel, pane.Model.Text);
        });
    }

    [Fact]
    public void No_key_ever_reaches_the_project_file()
    {
        UiThread.Run(() =>
        {
            var pane = Pane();
            foreach (var provider in AiProvider.All)
            {
                Type(pane.KeyBox(provider), $"secret-{provider.Id}");
                Enter(pane.KeyBox(provider));
            }

            pane.Provider.SelectedIndex = 2;
            Type(pane.Model, "gpt-custom");
            Enter(pane.Model);

            Assert.DoesNotContain("secret", File.ReadAllText(ProjectFile));
            Assert.DoesNotContain("key_", File.ReadAllText(ProjectFile));
        });
    }

    [Fact]
    public void A_file_that_cannot_be_written_shows_its_message_and_never_the_key()
    {
        UiThread.Run(() =>
        {
            var pane = Pane();
            File.Delete(ProjectFile);

            pane.Provider.SelectedIndex = 1;

            Assert.NotNull(pane.Fault);
            Assert.Equal("", pane.Note);

            Directory.CreateDirectory(SettingsFile);
            Type(pane.KeyBox(Claude), "sk-ant-123");
            Enter(pane.KeyBox(Claude));

            Assert.NotNull(pane.Fault);
            Assert.DoesNotContain("sk-ant-123", pane.Fault);
            Assert.Equal("", pane.Note);
        });
    }
}
