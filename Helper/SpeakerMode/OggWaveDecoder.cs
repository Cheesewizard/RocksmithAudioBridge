using NVorbis;
using System;
using System.IO;
using System.Text;

namespace RocksmithAudioBridge.Helper
{
	// Ogg Vorbis to 16-bit PCM WAV, in process with NVorbis (MIT). Replaces oggdec.exe, a GPL binary with no matching
	// source to offer. Samples are converted the way libvorbisfile's ov_read does for oggdec: scaled by 32768, rounded to
	// the nearest integer (ties to even) and clipped to 16 bits.
	internal static class OggWaveDecoder
	{
		private const int BLOCK_FRAMES = 4096;

		public static void Decode(string oggPath, string wavePath)
		{
			using (var vorbis = new VorbisReader(oggPath))
			using (var output = File.Create(wavePath))
			using (var writer = new BinaryWriter(output, Encoding.ASCII))
			{
				vorbis.ClipSamples = false;
				var channels = vorbis.Channels;
				var sampleRate = vorbis.SampleRate;

				// Rocksmith's music is stereo. Past two channels, Vorbis and WAV order the channels differently.
				if (channels < 1 || channels > 2)
				{
					throw new InvalidDataException($"Speaker Mode audio has {channels} channels; only mono and stereo are supported.");
				}

				WriteHeader(writer, channels, sampleRate, 0);
				var dataBytes = WriteSamples(vorbis, writer, channels);

				output.Position = 0;
				WriteHeader(writer, channels, sampleRate, dataBytes);
			}
		}

		// Decodes every sample and writes it as 16-bit little-endian PCM. Returns the data chunk's size in bytes.
		private static uint WriteSamples(VorbisReader vorbis, BinaryWriter writer, int channels)
		{
			var samples = new float[BLOCK_FRAMES * channels];
			var pcm = new byte[samples.Length * 2];
			long dataBytes = 0;

			int read;
			while ((read = vorbis.ReadSamples(samples, 0, samples.Length)) > 0)
			{
				for (var index = 0; index < read; index++)
				{
					var value = ToPcm16(samples[index]);
					pcm[index * 2] = (byte)value;
					pcm[index * 2 + 1] = (byte)(value >> 8);
				}

				dataBytes += read * 2;
				if (dataBytes > uint.MaxValue - 36)
				{
					throw new InvalidDataException("Decoded Speaker Mode audio is too long for a WAV file.");
				}
				writer.Write(pcm, 0, read * 2);
			}

			return (uint)dataBytes;
		}

		private static short ToPcm16(float sample)
		{
			var scaled = MathF.Round(sample * 32768f, MidpointRounding.ToEven);
			if (scaled > short.MaxValue) return short.MaxValue;
			if (scaled < short.MinValue) return short.MinValue;
			return (short)scaled;
		}

		// A canonical 44-byte PCM header: RIFF, a 16-byte fmt chunk, then the data chunk.
		private static void WriteHeader(BinaryWriter writer, int channels, int sampleRate, uint dataBytes)
		{
			const ushort bitsPerSample = 16;
			var blockAlign = (ushort)(channels * bitsPerSample / 8);

			writer.Write(Encoding.ASCII.GetBytes("RIFF"));
			writer.Write(36 + dataBytes);
			writer.Write(Encoding.ASCII.GetBytes("WAVE"));

			writer.Write(Encoding.ASCII.GetBytes("fmt "));
			writer.Write(16u);
			writer.Write((ushort)1);
			writer.Write((ushort)channels);
			writer.Write((uint)sampleRate);
			writer.Write((uint)(sampleRate * blockAlign));
			writer.Write(blockAlign);
			writer.Write(bitsPerSample);

			writer.Write(Encoding.ASCII.GetBytes("data"));
			writer.Write(dataBytes);
		}
	}
}
