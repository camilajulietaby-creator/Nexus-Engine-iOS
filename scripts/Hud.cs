using Godot;

namespace Nexus
{
    // Interfaz: botones para cambiar el clima, reloj, y el sol/luna.
    public partial class Hud : Control
    {
        private EnvironmentManager _env;
        private Label _clockLabel;
        private Control _skyIndicator;

        public override void _Ready()
        {
            _env = GetNode<EnvironmentManager>("/root/Main/EnvironmentManager");
            _clockLabel = GetNode<Label>("TopBar/ClockLabel");
            _skyIndicator = GetNode<Control>("TopBar/SkyIndicator");
            _skyIndicator.Draw += OnDrawSky;

            GetNode<Button>("WeatherBar/SunnyButton").Pressed += () => _env.SetWeather(EnvironmentManager.Weather.Sunny);
            GetNode<Button>("WeatherBar/CloudyButton").Pressed += () => _env.SetWeather(EnvironmentManager.Weather.Cloudy);
            GetNode<Button>("WeatherBar/RainyButton").Pressed += () => _env.SetWeather(EnvironmentManager.Weather.Rainy);
            GetNode<Button>("WeatherBar/SnowyButton").Pressed += () => _env.SetWeather(EnvironmentManager.Weather.Snowy);
        }

        public override void _Process(double delta)
        {
            if (_env == null) return;
            int h = (int)_env.HourOfDay;
            int m = (int)((_env.HourOfDay - h) * 60f);
            _clockLabel.Text = $"{h:00}:{m:00}";
            _skyIndicator.QueueRedraw();
        }

        private void OnDrawSky()
        {
            if (_env == null) return;
            var size = _skyIndicator.Size;
            float t = _env.HourOfDay / 24f;
            float x = t * size.X;
            float arc = Mathf.Sin(t * Mathf.Pi) ; // sube y baja a lo largo del día, solo de referencia visual
            float y = size.Y * 0.5f;

            if (_env.IsNight)
            {
                // Luna
                _skyIndicator.DrawCircle(new Vector2(x, y), 10, new Color(0.85f, 0.85f, 0.9f));
                _skyIndicator.DrawCircle(new Vector2(x - 3, y - 2), 3, new Color(0.7f, 0.7f, 0.78f));
                _skyIndicator.DrawCircle(new Vector2(x + 4, y + 3), 2, new Color(0.7f, 0.7f, 0.78f));
            }
            else
            {
                // Sol
                _skyIndicator.DrawCircle(new Vector2(x, y), 11, new Color(1f, 0.82f, 0.25f));
            }
        }
    }
}
