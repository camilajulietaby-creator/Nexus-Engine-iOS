using Godot;
using System.Collections.Generic;

namespace Nexus
{
    // Controla clima (sol/nublado/lluvia/nieve) y ciclo día-noche (sol, luna, postes de luz).
    public partial class EnvironmentManager : Node2D
    {
        public enum Weather
        {
            Sunny,
            Cloudy,
            Rainy,
            Snowy
        }

        [Export] public float DayLengthSeconds = 300f; // duración de un día completo (24h) en segundos reales
        [Export] public float StartHour = 9f;

        public Weather CurrentWeather { get; private set; } = Weather.Sunny;
        public float HourOfDay { get; private set; }

        private CanvasModulate _canvasModulate;
        private ColorRect _weatherOverlay;
        private CpuParticles2D _rainParticles;
        private CpuParticles2D _snowParticles;
        private AudioStreamPlayer _windPlayer;
        private AudioStreamPlayer _rainPlayer;
        private AudioStreamPlayer _snowPlayer;
        private readonly List<PointLight2D> _streetlights = new List<PointLight2D>();

        public bool IsNight => HourOfDay < 6f || HourOfDay >= 20f;

        public override void _Ready()
        {
            HourOfDay = StartHour;

            _canvasModulate = GetNode<CanvasModulate>("CanvasModulate");
            _weatherOverlay = GetNode<ColorRect>("/root/Main/UILayer/WeatherOverlay");
            _rainParticles = GetNode<CpuParticles2D>("/root/Main/UILayer/RainParticles");
            _snowParticles = GetNode<CpuParticles2D>("/root/Main/UILayer/SnowParticles");
            _windPlayer = GetNode<AudioStreamPlayer>("/root/Main/UILayer/WindPlayer");
            _rainPlayer = GetNode<AudioStreamPlayer>("/root/Main/UILayer/RainPlayer");
            _snowPlayer = GetNode<AudioStreamPlayer>("/root/Main/UILayer/SnowPlayer");

            // Los sonidos ambiente deben loopear
            SetLoop(_windPlayer);
            SetLoop(_rainPlayer);
            SetLoop(_snowPlayer);

            BuildStreetlights();
            ApplyWeatherVisuals();
            _windPlayer.Play();
        }

        private static void SetLoop(AudioStreamPlayer player)
        {
            if (player.Stream is AudioStreamWav wav)
                wav.LoopMode = AudioStreamWav.LoopModeEnum.Forward;
        }

        private void BuildStreetlights()
        {
            var gradient = new Gradient();
            gradient.SetColor(0, new Color(1f, 0.92f, 0.6f, 1f));
            gradient.SetColor(1, new Color(1f, 0.92f, 0.6f, 0f));

            var tex = new GradientTexture2D();
            tex.Gradient = gradient;
            tex.Width = 128;
            tex.Height = 128;
            tex.Fill = GradientTexture2D.FillEnum.Radial;
            tex.FillFrom = new Vector2(0.5f, 0.5f);
            tex.FillTo = new Vector2(1f, 0.5f);

            foreach (var poleMeters in WorldMap.LightPoles)
            {
                var light = new PointLight2D();
                light.Texture = tex;
                light.Position = poleMeters * WorldMap.MetersToPixels - new Vector2(0, 22);
                light.TextureScale = 1.6f;
                light.Energy = 0f;
                light.Enabled = true;
                AddChild(light);
                _streetlights.Add(light);
            }
        }

        public override void _Process(double delta)
        {
            HourOfDay += (float)delta * (24f / DayLengthSeconds);
            if (HourOfDay >= 24f) HourOfDay -= 24f;

            UpdateLighting();
            QueueRedraw();
        }

        private void UpdateLighting()
        {
            // Curva simple de luz ambiente según la hora
            float t = HourOfDay;
            float brightness;
            if (t < 6f) brightness = Mathf.Lerp(0.22f, 0.3f, t / 6f);
            else if (t < 8f) brightness = Mathf.Lerp(0.3f, 1f, (t - 6f) / 2f);
            else if (t < 18f) brightness = 1f;
            else if (t < 20f) brightness = Mathf.Lerp(1f, 0.3f, (t - 18f) / 2f);
            else brightness = Mathf.Lerp(0.3f, 0.22f, (t - 20f) / 4f);

            // El clima nublado/lluvioso oscurece un poco más
            if (CurrentWeather == Weather.Cloudy) brightness *= 0.85f;
            if (CurrentWeather == Weather.Rainy) brightness *= 0.7f;
            if (CurrentWeather == Weather.Snowy) brightness *= 0.9f;

            Color tint = IsNight
                ? new Color(0.35f * brightness / 0.25f, 0.38f * brightness / 0.25f, 0.55f * brightness / 0.25f)
                : new Color(brightness, brightness, brightness);

            _canvasModulate.Color = tint.Clamp(new Color(0.12f, 0.12f, 0.2f), new Color(1f, 1f, 1f));

            float lightEnergy = IsNight ? 1.0f : 0f;
            foreach (var l in _streetlights)
                l.Energy = Mathf.Lerp(l.Energy, lightEnergy, 0.05f);
        }

        public void SetWeather(Weather weather)
        {
            CurrentWeather = weather;
            ApplyWeatherVisuals();
        }

        public void CycleWeather()
        {
            CurrentWeather = (Weather)(((int)CurrentWeather + 1) % 4);
            ApplyWeatherVisuals();
        }

        private void ApplyWeatherVisuals()
        {
            _rainParticles.Emitting = CurrentWeather == Weather.Rainy;
            _snowParticles.Emitting = CurrentWeather == Weather.Snowy;

            switch (CurrentWeather)
            {
                case Weather.Sunny:
                    _weatherOverlay.Color = new Color(0, 0, 0, 0f);
                    break;
                case Weather.Cloudy:
                    _weatherOverlay.Color = new Color(0.5f, 0.5f, 0.55f, 0.18f);
                    break;
                case Weather.Rainy:
                    _weatherOverlay.Color = new Color(0.25f, 0.28f, 0.35f, 0.35f);
                    break;
                case Weather.Snowy:
                    _weatherOverlay.Color = new Color(0.85f, 0.88f, 0.95f, 0.25f);
                    break;
            }

            // Sonido ambiente: viento siempre de fondo (más fuerte si no hay lluvia/nieve tapándolo)
            _windPlayer.VolumeDb = CurrentWeather == Weather.Rainy || CurrentWeather == Weather.Snowy ? -18f : -10f;

            if (CurrentWeather == Weather.Rainy)
            {
                if (!_rainPlayer.Playing) _rainPlayer.Play();
            }
            else
            {
                _rainPlayer.Stop();
            }

            if (CurrentWeather == Weather.Snowy)
            {
                if (!_snowPlayer.Playing) _snowPlayer.Play();
            }
            else
            {
                _snowPlayer.Stop();
            }
        }
    }
}
